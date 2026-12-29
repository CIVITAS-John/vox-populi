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

**After a crash: nothing pressed** (tickets 5684 and 5690, 2026-12-17, `[C]` unit tests with fakes, offline only).
When a game has ended but a process of its instance stays alive (5545-P1c: the patch's D118 popup, vp64helper.exe and
its conhost.exe, after an EXE stack overflow) and the dialogwatch marker holds an exe-crash record, the teardown keeps
the claims, keeps the crash record, the popup and the leftovers in `pair.json`, and prints the popup word for word and
the `cli.py dismiss --button Close --patch-popup` command for the claim's owner to type; `--restore` then restores by
hash once `cli.py leftovers --json` is empty. 5684's first version pressed that waiver itself from the teardown; rule
0387 (D155 part 3) forbids a box waiver from any cleanup or failure path, and `test_safety_static.py` failed on main
(1 failed, 55 passed) until 5690 removed the press (the scan unchanged). Exact lines: `tools/mp/README.md`, runbook.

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
top or bottom edge (lobby, set-up screen, staging room: 960 px wide panels anchored at the bottom; their top moves with
the height, see the correction below the table), x from
the client centre. The offsets are the earlier live clicks converted at their 2554x1411 client (unit test: within 2 px
of 0915's and 0910's fractions):

| Control | XML ID | Anchor | Offset (UI px) |
|---|---|---|---|
| MULTIPLAYER | MultiplayerButton | centre | 0, -86 |
| STANDARD, INTERNET | StandardButton, InternetButton | centre | 0, -131 |
| lobby Host Game | HostButton | bottom | +312, -38 |
| lobby Refresh | RefreshButton | bottom | -209, -31 |
| the list's first row / its Join Game | ListingStack / JoinButton | panel top | -255, 127 / +365, 127 (until 2026-12-18: client top, 372) |
| set-up Host Game | LaunchButton | bottom | +312, -38 |
| staging Ready | LocalReadyCheck | panel top | +125, 135 (until 2026-12-18: client top, 380) |
| staging Fill with AI | FillAIButton | bottom | +107, -32 |

At 1914x1051 (D158) the same anchors give, for example, Ready at (1082, 272) and Fill with AI at (1064, 1019).

**Correction, 2026-12-18 (5545, ninth start)** `[C, the screens' own scripts and layout files]`: the lobby, set-up and
staging panels are not full height. Each script makes its panel the UI's height less `52 + 0.3 x (height - 768)` UI px,
so the panel's top, and all that hangs from it (the game list, the player boxes, Ready), moves with the height. The
fixed 372 and 380 px were right only at the 1411 px they were measured at. Centre of the list's first row: 372 at 1411,
264 at 1051, 199 at 835. At 1051 the old click was about four rows too low. Controls that hang from the bottom (Host
Game, Refresh, Fill with AI) were right at every height. `controls.py` `panel_top()`, tests for five heights.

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
| chat | EXE log `NetChat : Player N said "<text>"`: any chat line in a game whose script sent none; labelled `desync warning` / `resync scheduled` when the text is VP's (`TXT_KEY_VP_MP_WARNING_DESYNC` / `..._RESYNC_SCHEDULED`, read from the instance's own `CoreNewChatMessageText.xml` at run time, never stored, D83, or VP64's words for the desync warning, ticket 6047) | [L] the form: S8's chat lines carry their text; [C] the keys |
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
  - Oracles *(corrected 2026-12-15, ticket 5621; was: "Only the `gamesigns` oracle (the others compare the two
    machines' files)")*: a side checks `gamesigns` itself; `statsdb`, `digest` and `savediff`, when asked for, are
    prepared (SQLITE_LOGGING, `mp_turn_digest=1` through vpproxy.ini `server_cfg_extra`, each by hash) and collected on
    each side for `tools/mp/pair/twomachine.py`, which compares the two fetched jobs (research/03 mp-oracles.md 3.3).
    Until 5621 merges, main still runs gamesigns only (13.10). `--script sanity` plays on both sides, the host saves.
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
  *(2026-12-17, ticket 5683 [C]+[L]: the first J3, 5545-P1c, died on both machines before the menu with a stack overflow
  that the harness frame cap and the Steam overlay cause together, not the product (`known-crash-causes.md` K81). Until
  the harness fix lands, a J3 on Valve's steam_api runs with `C5_TIMING=1`, which reached the menu on oldpc.)*

### 13.10 Round 3, offline preparation of P1: J3, a 10-turn run, J4 (impl-5545, account B, branch `task-5545-live3`, 2026-12-15 from 21:19 EST)

Epic 5393's worker under lead-5393 (D419); MC line 2026-12-15 19:5x: J3 (laptop hosts `tb1-551mpk`, oldpc joins
`tb2-551mpk`), then a 10-turn run, then J4; >= 6 GB free commit on oldpc, no OWNER PLAYS, MC-B's grant per job, nothing
live before 5569's laptop GRANT END (about 04:00 EST 2026-12-16). This part is offline: no host, game or Steam touched.

- **Checks on main 9af1991bb** `[C]`: `tools/mp/tests` + `server/evidence/5545/test_job5545.py` 180 passed. The
  `--role host|join` path is unchanged since round 2 (13.8): the only later commit on the job's path, e24a0420a, changes
  documents and the `source` strings of the dialog templates. The inputs `submit5545.sh` ships are present and by hash:
  installer 0.1b8h1 `79552f28...1150`, VP's release DLL `68737006...`, Valve's `steam_api.dll` `b0fd893e...`, the
  1914 x 1051 front-end references, the three front-end Lua assets. The harness natives were not built in the worktree,
  and the main checkout's `bin` (2026-12-02) is older than `bg_helper32.cpp` (824d20a7a, 2026-12-12): stale. Built in the
  worktree on lead-5393's yes (quietlock `--light`, below normal, one core; 1 min).
- **Product (lead-5393 on MC-B's word, 2026-12-15):** J3 and the 10-turn run use **0.1b8h2** for VP 5.5.1, the newest
  released hotfix (2026-12-13), SHA-256 `d26b68242ef13bd28bb9147e5954c20acb6b916139a2b2e3586c0742b59833f4` (= the
  release's `SHA256SUMS.txt`). J2 (13.8) ran 0.1b8h1; `submit5545.sh` takes `PRODUCT=0.1b8h1|0.1b8h2` (default h2).
- **Finding: main's run_pair drops oracles on a split role without a word** `[C, tools/mp/pair/flow.py preflight at
  9af1991bb]`. With `--role host|join`, `--oracles all` (and no `--oracles`) becomes `gamesigns` alone (`spec` mapped to
  `SPLIT_ORACLES`), while a NAMED cross-machine oracle (`statsdb`, `digest`, `savediff`) is refused with exit 2 before any
  change. *Corrects the brief's reading "run_pair refuses --oracles all on a split role".* Ticket 5621 changes the
  mapping (lead-5393 #44425: a split role prepares SQLITE_LOGGING and `mp_turn_digest=1` by hash and collects for them).
- **The 10-turn form** `[C, unit tests 2026-12-15]`: `submit5545.sh mp10-host|mp10-join` = `--turns 10 --script sanity
  --oracles $ORACLES` on both sides, `--expect-min 35`, ORACLES by default **`gamesigns,statsdb,savediff`, without
  digest** (lead-5393, 2026-12-15 21:5x): 0.1b8h2 is cut from 5f60e939a, which lacks 5431's turn digest (e97d06e44), so
  its server never writes `mp-digest.tsv` and 5621's verdict would fail that case (exit 42); the digest's live leg is
  5431/5432's on a build that has it. The list goes to run_pair as given, never `all` (tools/mp/oracles' `all` is the
  one-machine default set: gamesigns, statsdb, digest, no savediff). *Replaced the same evening: "`all`, expanded by
  job5545 to gamesigns,statsdb,digest".* On main a named cross-machine oracle makes run_pair refuse (exit 2) instead of
  running gamesigns alone. `submit5545.sh` refuses the form unless the commit the job ships holds
  `tools/mp/pair/twomachine.py` (5621); the 10-turn pair runs from a local, never-pushed branch `run-5545-5621` =
  task-5545-live3 plus 5621's READY head dcc02c61f (lead-5393's rule). After run_pair the job records `collected` (path, bytes, SHA-256)
  of what 5621's verdict reads from its side: `stats.db` (user cache or the server run folder's `cache/`), the run
  folder's `mp-digest.tsv` (when digest is named) and `server.log`, and the turn-start autosaves `AutoSave_*` (not
  `AutoSave_Post_*` or `AutoSave_Resync*`, as savediff and twomachine.py read them) under
  `pair/moved/<copy>/Saves_multi|ModdedSaves_multi/`; run_pair 0 with one of them missing gives **exit 9**. Files over
  `tb.py fetch`'s 5 MB default are listed with a `--max-mb` hint (fetch both jobs with `--max-mb 64`, then
  `python -I tools/mp/pair/twomachine.py --host-job <host job> --join-job <join job> --out <dir> --oracles
  gamesigns,statsdb,savediff` from 5621's head).
- **`submit5545.sh` also** `[C]`: every submit carries `--grant` and `--by` (BY or TB_BY); the steps that start no game
  (j0, hashlist, convert, back, memprobe, autosaves-back, restore-ij) go as `--no-game` (before: only j0), so they never
  count against the laptop's `max_game_jobs` = 1; new steps `memprobe`, `autosaves-back` (FROM_JOB) and `restore-ij`
  (13.8's `instance.json` remedy: run_pair also writes set-dll's history into `instance.json`, flow.py install step, so
  after an MP side `back` can report it not byte-identical exactly as after the journey `[I]`); `DRY=1` prints the
  commands (the tests use it).
- **`memprobe.py`, the probe quiet-testbed.md 44 asked for** `[C; L on the workstation only]`: GetPerformanceInfo (commit
  total, limit and peak, kernel paged and nonpaged pool, system cache, handles), `outside_private_gb` (commit total less
  the summed private bytes, with the count of unread processes), the 12 largest kernel pool tags by paged and nonpaged
  bytes (NtQuerySystemInformation class 22, the tag's four characters only), `rtss_running`, and `--floor GB` (exit 4
  under it). One read-only run on the workstation (2026-12-15 21:27 EST, Python 64-bit, no admin) read every field: 3,085
  pool tags, 0 processes unread; it has not run on oldpc's Python 3.8 yet (P1's first job).
- **Wall-time estimate per side** `[I, from 12.4's job 3 (494 s for a one-turn pair, workstation), 13.6-13.8 (oldpc: launch
  7 s, mod activation 82 s, product install about 1 min), 12.5's 2 s sanity chunks]`: J3 15-25 min (`--expect-min 20`,
  timeout 5400); the 10-turn run 25-40 min (tiny map, early turns; `--expect-min 35`); memprobe, hashlist, convert,
  back, autosaves-back 1-5 min each (laptop uploads 2-5 min through ProxyJump oldpc). P1 whole: about 2.5 h with the
  host-first ordering and the backs, if nothing waits on oldpc's commit.

### 13.11 Round 3, grant 5545-P1a: the claim refusal on both testbeds, and the backs (impl-5545, branch `task-5545-live4`, 2026-12-16 02:43-03:09 EST)

MC-B's TB_GRANT 5545-P1a (#44671 on 0136): laptop prep, J3, the backs on both machines; not the 10-turn pair. Every job
ran from `02fbfe9b0` (task-5545-live3's head). Product 0.1b8h2 (`d26b6824...33f4`), VP's release DLL `68737006...`.

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261216-024328-b226 | laptop | L1 hashlist tb1-551mpk | 02:43-02:47 | rc 0, 16,065 files, identical to round 2's last list 20261213-205837-a0d7; the restore reference |
| 20261216-024735-f377 | laptop | L2 convert tb1-551mpk | 02:47-02:50 | rc 0 (set-steam valve 0, verify 0) |
| 20261216-025043-38ad | oldpc | O4 memprobe | 02:51 | rc 0: free commit 6.36 GB (floor 6), commit 11.93 of 18.29 GB, kernel paged 2.47 / nonpaged 0.83 GB, 5.07 GB outside process private bytes, RTSS not running |
| 20261216-025043-e75a | laptop | L3 mp-host (Game-ab691a) | 02:50-02:54 | **exit 3 at run_pair's claim step, 2 s in; no game started** |
| 20261216-025450-6fde | oldpc | O5 mp-join | 02:54-02:55 | **exit 3, the same refusal** |
| 20261216-025648-e65c / -025650-8f3a | oldpc / laptop | back | 02:57-03:00 | rc 0; `instance.json` byte-identical on both, so no restore-ij |
| 20261216-030145-1c3d / -9785 | oldpc / laptop | autosaves-back | 03:02-03:04 | rc 0, 0 autosaves removed, verify 0 |
| 20261216-030516-9b43 / -2002 | oldpc / laptop | hashlist | 03:05-03:08 | rc 0 |

- **Finding: run_pair's split role cannot claim a copy inside a testbed job** `[L both machines, C tools/harness/pool.py
  resolve, tools/queue/owners.py ticket_facts]`. run_pair claims with `--ticket` (`tools/mp/pair/harness.py` claim), and
  `pool.resolve` refuses a ticket that is neither in the queue store nor a tracker file on git's `main`. A testbed job
  has neither: on the laptop the store holds no 5545 ("not published") and there is no git (`FileNotFoundError`); on
  oldpc there is no store at all and the job's `src` is no repository ("no branch main in ...\jobs\<id>\src"). The
  refusal, as logged: `pool.py claim tb1-551mpk refused (rc 2): refused: unknown ticket: 5545 is neither on the queue
  (not published) nor a tracker file on main (FileNotFoundError: [WinError 2] The system cannot find the file
  specified)`. job0934's journey (J2, 13.8) claims without a ticket, so round 2 never met it; tonight was the first run of
  `--role` on a testbed. Nothing was worked around in the window.
- **Fix (route (a), lead-5393 and MC-B, offline on `task-5545-live4`)** `[C, unit tests; not yet live]`: `job5545.py`'s
  mp side claims the copy itself first, without a ticket, under run_pair's own `--owner mp-<ticket>-job`, with the job's
  pool folder and instance roots (as job0934's journey); flow.claim then finds it "held already by mp-5545-job (kept)"
  and skips pool's ticket check. The job releases the claim after run_pair only when `pair.json` was read, its
  `to_restore` is empty and `cli.py status` says no game runs; otherwise it keeps it (as run_pair keeps its own).
  `job5545.json` `claim` records owner, `ticket: null`, why, pool's LOUD line (a box on a ticketless claim goes to the
  MC's desk) and `released` or `kept`. `tools/harness/pool.py` and `tools/mp/` are unchanged.
- **The backs' hash lists are not fully equal** `[L]`: every install, Documents and `instance.json` file is equal to the
  reference; only the harness's `run\` folder differs. tb2-551mpk against O2 (20261215-214544-0a16): `run\harness.log`
  added, `run\steam-api-history.jsonl` and `run\verify-cache.json` changed; tb1-551mpk against L1: the same three added.
  They are provision.py's and cli.py's own records (set-steam history, the verify cache, the refused run_pair's
  preflight `cli.py status`/`leftovers` log), the class round 2 left too (13.9: "J0 but two run\ files"); the changed
  pair on tb2 has no pre-copy, so it cannot be put back by hash. Reported to lead-5393 for a ruling, not removed. lead-5393's ruling (2026-12-16 03:2x): not put back, the copies themselves are restored; MC-B confirms or overrules against the grant's `cmp_hashlists equal` term. From the next grant `server/evidence/5545/runfiles.py` (`submit5545.sh runfiles-save` before the first job, `runfiles-restore FROM=<fetched save job>` after autosaves-back, before the final hash list) saves these three files by SHA-256 into the job's out and puts them back by hash (an added one removed, a changed one rewritten; only these three names) `[C, unit tests]`.
- **Times** `[L]`: a laptop submit returns its `submitted` line in about 5 s but the command ends about 2 min later; a
  no-game job on either machine took 1-4 min; L3's upload of the installer to the laptop 21.1 MB.

### 13.12 Round 3, grant 5545-P1b: both machines under the game floor before any change (impl-5545, branch `task-5545-live5`, 2026-12-16 06:32-06:38 EST)

MC-B's TB_GRANT 5545-P1b (#44834 on 0136; request #44832): runfiles-save, GRANT START hash lists (the new restore
reference), convert both, J3, the 10-turn pair (skipped if J3 failed or could not start by 08:45), fetch and the
two-machine verdict, the backs; laptop memprobes added before L3 and L4 because 5632's laptop probe at 06:25 read 5.99 GB.
Term 3: a probe under the 6 GB floor skips the game step, no override. Every job from `f8943cdbb`.

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261216-063211-b485 | oldpc | memprobe (before its first job: RTSS and floor) | 06:33 | **exit 4: free commit 5.74 GB**, RTSS not running |
| 20261216-063211-afae | laptop | runfiles-save tb1-551mpk | 06:34 | rc 0 (read only; three run\ records saved in the job out) |
| 20261216-063449-5df1 | laptop | memprobe (Lm1) | 06:36 | **exit 4: free commit 5.93 GB**, RTSS not running |

- **Result** `[L]`: J3 and the 10-turn pair were not run; nothing else was started (no hash list, no convert, no back),
  because neither machine could start a game and every later step would only have changed the copies to put them back.
  No job wrote into an instance (memprobe reads processes; runfiles-save reads three files and writes into its job out
  only), so `tb1-551mpk` and `tb2-551mpk` stay as at P1a's GRANT END (13.11; lists `20261216-030516-2002` and `-9b43`,
  both on their own `steam_api.dll`). GRANT END #44838, accepted by MC-B. The numbers, the pool tags and the reading
  that oldpc's file-walking jobs grow its kernel paged pool `[I]` are in quiet-testbed.md 44.
- **Lesson for the next grant** `[L]`: probe both machines FIRST, before any hash list or other file-walking job, and only
  then take the GRANT START lists; the probe costs a minute and decides whether anything else is worth starting. MC-B
  asked the MC (#44840) about a reboot of both machines and about mysqld (2.4 GB) on oldpc; a new grant follows freed
  memory. J3 and the 10-turn pair stay open; the job order of 13.11's hand-over is unchanged, with the probes moved first.

### 13.13 Round 3, grant 5545-P1c: J3 ran, both EXEs crashed before the main menu (impl-5545, branch `task-5545-live6`, 2026-12-17 04:00-05:10 EST)

MC-B's TB_GRANT 5545-P1c (#45426 on 0136, request #45423; order change #45476: 5638-O1 lapsed, so P1c started at
04:00 without waiting for it). The job order of 13.12's lesson: memprobes on both machines first, runfiles-save, GRANT
START hash lists, convert, J3, the 10-turn pair, fetch and verdict, the backs. Every job from `7af9cb806`. Job outputs
fetched to `C:/c5-64bit-work/5545/live6/<job>/` on the workstation (not committed); the small evidence files are in
`server/evidence/5545/p1c/` (both sides' `exe-crash.txt`, `run_pair.log`, `pair.json`, `Lua.log`, and `vpproxy.log`
from 0 s to the exe-crash LOUD line).

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261217-040047-ecde / -4866 | oldpc / laptop | memprobe (step 0) | 04:01-04:02 | rc 0: free commit **24.49 GB** (oldpc, F: page file since 12-16) / **6.46 GB** (laptop), RTSS not running |
| 20261217-040315-77df / -39ef | oldpc / laptop | runfiles-save | 04:04-04:05 | rc 0, fetched, hashes equal after the fetch |
| 20261217-040620-cf35 / -be8a | oldpc / laptop | hashlist (GRANT END reference) | 04:08-04:09 | rc 0; against the hand-over references (13.12): 16068 files, nothing added, removed or changed |
| 20261217-041038-a326 / -59e7 | oldpc / laptop | convert (Valve's `b0fd893e...`) | 04:12-04:13 | rc 0 |
| 20261217-041329-f1e4 / -1991 | oldpc / laptop | memprobe before J3 | 04:14-04:15 | rc 0: 24.37 GB / **6.08 GB** (the laptop lost 0.38 GB in 13 min of file-walking jobs, kernel paged 3.32 to 3.68 GB) |
| 20261217-041541-f7f9 | laptop | L3 mp-host, `Game-6dacd6` | 04:17-04:25 | **exit 8** |
| 20261217-041739-966a | oldpc | O5 mp-join, same game | 04:18-04:26 | **exit 8** |

- **J3 symptom** `[L]`, cause not known: both sides laid 0.1b8h2 by its installer (VP's release DLL `68737006...`), and
  the launch passed its start-up watch (11.7 s laptop, 8.4 s oldpc). Both `Lua.log` end at the DLL's `POSTPROCESS` line
  about 13 s after launch; run_pair's menus step waits for the main menu's line in `Lua.log` (limit 900 s), and it never
  came. The proxy log is quiet from about 27 s (oldpc) or 37 s (laptop), the farm guard's swaps, until the exe-crash LOUD line. At 296.1 s (oldpc,
  04:24:12) and 306.6 s (laptop, 04:23:25) after the proxy's start the EXE died: the proxy's `exe-crash.txt` on both sides records
  **0xC00000FD EXCEPTION_STACK_OVERFLOW** at KernelBase on the proxy's boot thread (the EXE's main thread;
  crashes-huge-load.md); the process exit code was 0xC0000005 (the filter ran on the overflowed stack). On oldpc the
  256 stack slots read hold one EXE return chain repeating every 0x80 bytes: deep recursion inside the EXE itself
  `[C, exe-crash.txt]`. The patch's D118 popup came up (vp64helper.exe, "Vox Populi 64-bit patch: error report", buttons
  Open folder and Close); run_pair's dialog watch saw it, and the teardown found "a process of the copy still alive 90 s
  after its game ended" (cli.py leftovers exit 7: the helper and a conhost.exe child), so run_pair put nothing back and
  kept its claims (12 items on the laptop, 11 on oldpc). This was the first launch ever of the `*-551mpk` copies under
  the patch; J1 and J2 (tb2-551, mods form, 12-13, 13.6 and 13.8) reached the front end on Valve's file with the overlay
  loaded. Root cause: ticket 5683 (D185); the server's reports `VP64/reports/20261217-042417` (oldpc) and
  `-042329` (laptop) were copied off the copies before the close (`server/evidence/5545/copyreport.py`).
- **The 10-turn pair was skipped** (J3 failed). No retry in this grant.
- **Getting a kept pair back** `[L]` (each job one at a time, on MC-B's word #45521 and #45541): (i) `cli.py -i <copy>
  leftovers --json` (read only) named the helper and the conhost; (ii) the dialog watch's marker (`dialogwatch.py marker
  --instance <copy>`, read only) gave the box's text word for word; (iii) `copyreport.py` copied the report folder;
  (iv) the claim's owner closed the popup with `cli.py -i <copy> dismiss --button Close --patch-popup --requested-by ...`
  (ticket 0479; outcome closed on both); (v) leftovers again: empty on both (the conhost ended with the helper);
  (vi) `run_pair.py --restore <the J3 job's out\pair> --owner mp-5545-job` rc 0 on both: the edited front-end and mod
  files copied back by hash, the installer removed (exit 0), `set-dll --previous` (DLL `5b131612...`), the settings files
  by hash, the new report moved out, `verify --quick` rc 0. These raw jobs need the kept job's own pool and the
  instance roots in their environment (`--env C5_POOL_DIR=<root>\jobs\<J3 job>\work\pool --env C5_POOL_OWNER=mp-5545-job
  --env C5_INSTANCES_ROOTS=<root>\instances` and the two other instance-root keys), because the claim lives in that
  job's pool (as job0934's recover phase does). Then step g: `back` (instance.json differed from step b on both, as in
  13.8), `restore-ij` (the `gbe-off\instance.json.pre` back, equal to step b's hash), autosaves-back (0 removed),
  runfiles-restore (all three ok), hashlist.
- **End state** `[L]`: cmp_hashlists against step b: oldpc 16068 to 16135 files, **added 67, removed 0, changed 0**;
  laptop 16068 to 16132, **added 64, removed 0, changed 0**. Added are only the records of the copies' first launch:
  `Logs\` (game logs and `Logs\VP64` run folders), `cache\` (5 Civ5 databases, 17 localization databases), the three
  `install\*.lnk`, `install\crashlogs\instruments.log`, and `run\` harness records (audio.log, shim.log,
  harness_state.json, dialogwatch.log, `dll-original\`, `evidence\` with the dialog picture and dismiss record,
  `crash\` with crash.collect's minidumps and WER reports, and `dialog_open.json`, which dialogwatch archives at the
  copy's next launch). They stay, for 5683 and until MC-B rules. GRANT END #45560 (0136) / #45561 (5545).
- **For the next try** `[I]`: J3 waits on 5683. A second run would show whether the crash comes at about 300 s whatever
  the step (a timer) or only in the modpack front end; a smoke of one `*-551mpk` copy to the main menu alone (no network
  game) would separate the copy's front end from the MP flow.
  *(Superseded 2026-12-17: the cause is the harness's frame cap beside the Steam overlay, K81, fixed by 5687 on main
  `5d0e19603`; J3 runs again with the cap on under 5545-P1d, 13.14.)*

### 13.14 Round 3, grant 5545-P1d: J3 again with 5687's frame cap fix (impl-5545, branch `task-5545-live7`, 2026-12-17 from 10:21 EST)

**Offline part** (2026-12-17 10:21-10:4x EST) `[C, unit tests]`:

- Branch `task-5545-live7` = `task-5545-live6` + origin/main (5684, 5690, 5687 and 5683's `gbeoff.py`). Tests
  `tools/mp/tests` + `server/evidence/5545`: 253 passed on the merge, 257 with this round's code.
- **After 5690, run_pair presses nothing after a crash**: it keeps its claims, records `instances.<copy>.popup` and
  `.alive` in pair.json, prints the popup and the CLOSE BY HAND and THEN `--restore` commands, and exits with the crash's
  own code (8 in P1c) or 12 when only the restore failed. `job5545.py --phase mp` passes run_pair's exit on as before; its
  job-local claim (13.11's fix (a)) is now kept also when pair.json's `claims_kept` is not empty or an instance holds a
  popup or a living process (`pair_report.held`), not only when `to_restore` is not empty or cli.py sees a game: with the
  helper alone alive cli.py sees no game, and the job would otherwise have released the claim that the CLOSE BY HAND
  command needs.
- **restore-ij and the empty gbe-off** (5683-O1 and 5687-O1 had to run 5683's `gbeoff-move` first): `restore_file.py
  --drop-pre` removes the copy's `gbe-off` folder after both `.pre` copies are dropped when it is empty, never when
  anything is left in it (then `restore_file.json` `gbe_off.left` names the entries); 3 tests.
- Natives: 5687's GAP set (MC #45765), copied, never linked, from `C:/c5-64bit-work/5687/natives-bin`, SHA-256:
  `focus_guard.dll` c188b7e1d0ac032a871d65f8667c627ffe98d2c90941db7ded83047872caf088, `bg_helper32.exe`
  0b10bd4cfbd5496b2a2ddf0b6525e7ebb78904a873fb27b27e5103467eecac4b, `probe_first.dll`
  27cc8927e5761e558f2503c1981cab59a924b5e7ebc25c078e970bb83945f8a9, `probe_static.dll`
  db83b3fb14eb88d8fb33ace3e21ca2140a1c32489a1d1177b4361e9ce754ef6d, `stand_in.exe`
  a417c803e2f892749308981e992ec4cb63b8be7179ba81dcd5949c5e0c751643, `stand_in_static.exe`
  b6e6bb2fbb3c6d4c5bf51d7d1c9a6086b7cf06e2a5114d87cf23a280ef75771b.
- Uploads checked by SHA-256 on the workstation: installer 0.1b8h2 `d26b6824...33f4`, VP 5.5.1 release DLL
  `68737006f15cc86f8a5f322f6ca0bbee999162a87837379d2d60d59228645d62`, Valve's `steam_api.dll` `b0fd893e...f1d10f`.
- Step b references: laptop `tb1-551mpk` = P1c's GRANT END list `20261217-050712-a731` (16132 files, local copy's
  `job0934.json` SHA-256 ed513b8b...857f); oldpc `tb2-551mpk` = 5687-O1's END list `20261217-095324-d32b` (16241 files,
  9011d992...6359).

**Live part** (MC-B's TB_GRANT 5545-P1d #45968; GRANT START #45970 (0136) / #45971 (5545) 10:33 EST, both tb.py
queues empty, no foreign load):

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261217-103339-dd83 | oldpc | memprobe (step 0) | 10:34 | rc 0: free commit 22.92 GB (limit 34.29), RTSS not running |
| 20261217-103339-0bdf | laptop | memprobe (step 0) | 10:36 | **exit 4: free commit 5.95 GB** (12.31 of 18.25 GB, page file off), kernel paged 3.95 GB, RTSS not running |

- **Stopped at step 0** `[L]` under the grant's floor term (6 GB, never lowered, no override): nothing else was submitted,
  neither copy was read or written, nothing to restore. GRANT END #45987 (0136) / #45988 (5545) 10:40. The probes'
  JSON is in `server/evidence/5545/p1d/`; the readings and the laptop's drift are in `quiet-testbed.md` 44.
- **State of the copies**: as at their last END lists (laptop `tb1-551mpk` = `20261217-050712-a731`, oldpc
  `tb2-551mpk` = `20261217-095324-d32b`), both on their own `steam_api.dll`.
- **Open**: J3 with 5687's natives, the 10-turn pair, the verdict; the job order above is unchanged. The laptop needs
  free commit at or above 6 GB at the grant's start (its page file back on, the owner's reboot, MC #45417). MC-B
  accepted the GRANT END; the MC put the laptop reboot to the owner as 5545's blocker (#45991); MC-B grants P1d again
  after it (lead-5393, 2026-12-17 10:4x). Compared with P1c the laptop lost 0.51 GB of free commit in 6.5 h (6.46 to
  5.95 GB) while its kernel paged pool grew 0.63 GB (3.32 to 3.95 GB).

**P1d again, eighth start** (impl-5545, branch `task-5545-live8`, 2026-12-17 from 18:31 EST). The owner rebooted the
laptop at 12:22 with its 16 GB page file on (26.3 GB free commit, MC #46050); the workstation's blue screen at 11:39
ended the seventh start's session. Offline part `[C, unit tests]`, 18:31-18:5x EST:

- Branch `task-5545-live8` = `task-5545-live7` @`538d76f9f` + origin/main `f780d4f78` (clean merge). Tests `tools/mp/tests`
  + `server/evidence/5545`: 257 passed (as the seventh). Pushed with `git push origin <branch>`, never `-u` (MC #46056:
  `-u` writes the shared `.git/config`, which the 11:39 crash left all NUL bytes).
- Natives: the same 5687 GAP set, copied from `C:/c5-64bit-work/5687/natives-bin`; all six SHA-256 equal to the seventh's
  list above. 5695 (the guard's relay naming, merged `55d4501f6`) changes only a log line and is not shipped here.
- Uploads equal by SHA-256 to the list above (installer `d26b6824...`, VP DLL `68737006...`, Valve `b0fd893e...`); the
  three front-end assets as before. Every shipped module imports (`job5545`, `runfiles`, `memprobe`, `job0934`,
  `run_pair`, `gbeoff`, `twomachine`); DRY submits of every step print the expected commands.
- Trap `[L]`: `submit5683.sh` has no `DRY` mode. A `DRY=1 GRANT=DRYRUN` call of its `gbeoff-list` went to tb.py for real
  and was refused only because `DRYRUN` is no grant id; nothing ran. Check such steps by reading the script instead.
- Step b's references are unchanged since the seventh start: neither copy was touched by P1d's step-0 stop, and
  5622-F1 (account A, 13:04-19:20) ran on the `tb1-551` copies, not on `*-551mpk`. The laptop's only job on
  `tb1-551mpk` after `a731` is 5683's `crashcopy` (05:20), which reads `run\crash` into its own out and writes nothing
  on the copy (`copycrash.py`) `[C]`.

Live part of the eighth start (MC-B's TB_GRANT 5545-P1d #46280 (0136) / #46281 (5545), 18:36 EST: oldpc at once,
steps 0 to c on oldpc alone allowed, the laptop after 5622-F1's laptop GRANT END). GRANT START oldpc #46282 / #46283
18:37 EST (hard end 21:37). Every job from `377f8c6ed` or later on `task-5545-live8`; outputs fetched to
`C:/c5-64bit-work/5545/live8/<job>/` (not committed).

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261217-183656-8409 | oldpc | 0 memprobe | 18:37 | rc 0: free commit **23.45 GB** (limit 34.29), kernel paged 3.38 GB, RTSS not running |
| 20261217-183846-6d3d | oldpc | a runfiles-save `tb2-551mpk` | 18:39 | rc 0, fetched, the three hashes equal after the fetch |
| 20261217-184005-3938 | oldpc | b hashlist | 18:41 | rc 0; against `d32b`: 16241 files, added 0, removed 0, changed 0 |
| 20261217-184222-b209 | oldpc | b2 gbeoff-list | 18:43 | `gbe-off` present and empty |
| 20261217-184323-1903 | oldpc | b2 gbeoff-move `EMPTY_OK=1` | 18:44 | rc 0, moved whole into the job's out (nothing deleted) |
| 20261217-184424-f619 | oldpc | c convert (Valve's `b0fd893e...`) | 18:45 | rc 0 |
| 20261217-190446-43f0 | laptop | 0 memprobe (GRANT START laptop #46296 / #46297 19:05, after 5622-F1's END 19:03) | 19:07 | rc 0: free commit **22.53 GB** (limit 31.83, page file back), kernel paged 3.57 GB, RTSS not running |
| 20261217-190747-6d8e | laptop | a runfiles-save `tb1-551mpk` | 19:09 | rc 0, fetched, hashes equal |
| 20261217-190952-147b | laptop | b hashlist | 19:12 | rc 0; against `a731`: 16132 files, added 0, removed 0, **changed 1: `run\verify-cache.json`** (a harness run record, the class of 13.11; not from 5683's crashcopy, which writes nothing on the copy; which job rewrote it is not known `[I]`) |
| 20261217-191403-e002 / -191604-ecc0 | laptop | b2 gbeoff-list / gbeoff-move `EMPTY_OK=1` | 19:15 / 19:17 | `gbe-off` present and empty; moved whole into the job's out |
| 20261217-191818-3c26 | laptop | c convert | 19:20 | rc 0 |
| 20261217-192035-9446 / -b4a2 | laptop / oldpc | d memprobes before J3 | 19:22 / 19:21 | rc 0: 21.75 GB (paged 4.15) / 22.86 GB (paged 3.81), RTSS not running |
| 20261217-192312-ba02 | laptop | d L3 mp-host, `Game-96ae6c` | 19:23-19:44 | **exit 10 (the game did not start)**: main menu after 79 s, host lobby, "1 joined after 56 s", then no active turn on both within 900 s; everything put back |
| 20261217-192454-8647 | oldpc | d O5 mp-join, same game | 19:25-19:30 | **exit 7 (join failed)**: "tb2-551mpk in the host's staging room: not within 120 s"; everything put back (verify --quick rc 0; to_restore, claims_kept, held empty) |

- **The frame cap fix holds live** `[L]` (5687, K81): with the cap on and Valve's file beside the signed-in client,
  oldpc's EXE passed the start-up watch (8.1 s) and reached the main menu after 55 s; no stack overflow, no popup.
- **The first J3 failed at the joiner's lobby clicks** `[L]`: MULTIPLAYER, STANDARD, INTERNET and Refresh worked
  (two `RequestLobbies` in `net_connection_debug.log`); at the second Refresh the lobby filter kept the host's game
  (`Lua.log`: `vp64 run_pair: listing Game-96ae6c 1 of 1`, then `1 of 2`, the list counting another lobby). run_pair
  then clicked the first row at client px (702, 372) and its Join Game at (1322, 372) (controls.py, 0915's one-machine
  calibration), and for the 120 s of the join wait neither `Lua.log` nor `net_connection_debug.log` had one more line:
  no join attempt reached the network layer. The failure picture (`cli.py shot` of the cloaked window) is all black,
  so it does not show where the clicks landed. This was the first run of the joiner's row and Join clicks on a real
  Steam INTERNET list; the offsets were calibrated on one machine (0915, section 9's control table) `[I]`.
- **Withdrawn 2026-12-18 (ninth start, below): the peer described here was most likely not oldpc.** The 2026-12-17 text:
  But the Join click did land `[L]` (corrected 2026-12-17 19:4x from the host's log; the line above first read "no
  join attempt reached the network layer", which holds for the joiner's own log only). The host's
  `net_connection_debug.log` has, about 55 s after its lobby was up: a Steam P2P session request from the oldpc
  account, `Connection request received from`, `Connection response sent to`; 39 s later `Connection closed with`;
  then `P2P Connection Failed ... Timeout`. run_pair's host counted the request as "1 joined after 56 s", pressed on to
  the start and waited 900 s for an active turn on both (exit 10). A second connection request from the same account
  reached the host about 2 min after the joiner's game had been stopped (run_pair: "no process left"); not explained,
  `[I]` a late delivery by Steam's relay. The joiner's own `net_connection_debug.log` never got the line
  `Checking Steam lobby migration` within its 120 s wait. These logs name both Steam accounts' persona names and ids:
  they stay in the fetched jobs, never in evidence, research or posts.

The diagnostic retry (lead-5393 #46325: one more pair, the joiner visible on oldpc, pictures at each lobby step;
`JOIN_VISIBLE=1` of `submit5545.sh`, commit `152398949`, 3 tests):

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261217-194901-0135 / 20261217-194900-adc6 | laptop / oldpc | memprobes | 19:50 | 21.65 / 22.57 GB, RTSS not running |
| 20261217-195153-145a | laptop | L3 mp-host, `Game-35a628` | 19:53-19:56 | **exit 6**: "INTERNET on tb1-551mpk did not apply the multiplayer defaults with WORLDSIZE_TINY"; main menu after 78 s, then MULTIPLAYER, STANDARD, INTERNET left no line in `Lua.log`; everything put back |
| 20261217-195336-6a31 | oldpc | O5 mp-join, visible, same game | 19:54-20:27 | **exit 7**: main menu after 55 s; the game never listed (74 refreshes in 1819 s); everything put back |
| 20261217-195718-77da | laptop | memprobe | 19:58 | 21.75 GB |
| 20261217-195924-af0b | laptop | L3 mp-host again, same game (the joiner was still refreshing) | 20:01-20:04 | **exit 6**, the same step and the same empty `Lua.log`; everything put back |

- **The laptop's front-end clicks stopped working** `[L]` between the first attempt (19:26: MULTIPLAYER to the host
  lobby worked) and 19:55: twice in a row the three clicks after the main menu left no trace. Cause not known `[I]`
  (the clicks returned rc 0; the cloaked window's failure picture is black). No further submit (one retry only).
- **The visible mode works** `[L]`: the joiner's failure picture (Visual Checks feed, issue 5545, oldpc 20:26, pulled
  to the workstation's store) shows the INTERNET GAMES screen with an empty list and the Refresh button under the
  pointer with its tooltip. No row was ever drawn, so the retry does not show where the row and Join clicks land;
  `join_views` stayed empty (they start once the game is listed).

Step g, laptop `tb1-551mpk`:

| job | step | time (EST) | result |
|---|---|---|---|
| 20261217-200606-f541 | back | 20:09 | rc 0; `instance.json` not byte-identical (set-dll's history, `2ab479db...`), `gbe-off\instance.json.pre` = step b's `9563135f...` |
| 20261217-201036-b868 | restore-ij (`WANT` step b, `HAVE` now) | 20:12 | rc 0; the empty `gbe-off` removed (R2 of the seventh start, live) |
| 20261217-201227-4146 | autosaves-back `FROM_JOB=...190952-147b` | 20:15 | rc 0, 0 removed, verify 0 |
| 20261217-201531-876d | runfiles-restore `FROM=` step a `6d8e` | 20:17 | rc 0, the three run records ok |
| 20261217-201751-86c3 | hashlist | 20:20 | rc 0 |

- **End state, laptop** `[L]`: against step b 16132 to 16193 files, **added 62, removed 1, changed 17**, all records of
  the three launches: `Logs\` (game logs, `Logs\VP64\old\` run folders), `cache\` databases, two new `ModUserData\*.db`
  (written by the front end's mods at the main menu), the three `install\*.lnk`, `install\crashlogs\instruments.log`,
  and `run\` harness records (`audio.log`, `shim.log`, `harness_state.json`, `dialogwatch.log`); `run\dialog_open.json`
  (P1c's stale marker) is gone, archived by dialogwatch to `run\evidence\dialog_stale_20261217_192457.json`. No game,
  DLL, mod or settings file differs from step b.

Step g, oldpc `tb2-551mpk`: back `20261217-202815-24c4` (instance.json not byte-identical, `3de56d78...`; `.pre` =
step b's `77936dbd...`), restore-ij (the empty `gbe-off` removed), autosaves-back `FROM_JOB=...184005-3938` (0 removed),
runfiles-restore `FROM=` step a `6d3d` (three ok), hashlist `20261217-203553-ebe7`, all rc 0, 20:28-20:38.

- **End state, oldpc** `[L]`: against step b 16241 to 16278 files, **added 37 (all under `Logs\`), removed 0, changed
  20** (game logs, `cache\` databases, the three `install\*.lnk`, `install\crashlogs\instruments.log`, `run\` harness
  records). No game, DLL, mod or settings file differs. Both copies are on their own `steam_api.dll` again. GRANT END
  #46396 (0136) / #46397 (5545) 20:39. Small evidence (run_pair logs without the polling lines, memprobes, both
  cmp_hashlists outputs) in `server/evidence/5545/p1d/eighth/`; full jobs in `C:/c5-64bit-work/5545/live8/`.

**Result of P1d** (2026-12-17): J3 FAILED; the 10-turn pair and the verdict were not run. No new grant tonight (MC-B,
relayed by lead-5393 20:5x: the testbeds go to the MT AI series).

**Next step** (lead-5393 20:5x, on MC-B's order; all `[I]` until measured):

- **(A) Why the P2P link closed.** *(2026-12-18: the premise is withdrawn, see the ninth start below.)* The host's times in ba02's `net_connection_debug.log` (seconds since boot): lobby up
  25480, P2P session request 25534, connection response sent 25535, closed 25574 (39 s), `P2P Connection Failed:
  Timeout` 25633; a second request 25748, closed 23 s later. The joiner's log has nothing after its second
  `RequestLobbies` (351883). **H1** `[I]`: Windows Defender Firewall blocks the copies' EXE paths inbound. Each new
  copy raises the firewall alert at its first launch (quiet-testbed.md section 34's TRAP), and D397 has agents press
  Cancel (keep blocked). So the joiner's request reaches the host, but the host's reply or the P2P session's return
  path never reaches the joiner, and the host times out. 0934's same method passed only over loopback on one machine,
  where the firewall does not apply. **H2** `[I]`: the joiner's logs are not flushed before the launcher's stop.
  That would explain its empty log, not the close. **Read-only check for H1**, a light tb.py job per machine:
  `netsh advfirewall firewall show rule name=all dir=in verbose`, filtered to the copies' install paths (`tb1-551mpk`,
  `tb2-551mpk`; `tb1-551` for comparison), and `netsh advfirewall show allprofiles state`. Whether these need
  elevation is `[I]`; a refusal is recorded. Changing any firewall rule ("Allow access") is the owner's decision (D397),
  never an agent's. If H1 holds, the fix is a question for the owner through MC-B.
  **Read 2026-12-17 20:44-20:46 EST** under MC-B's TB_GRANT 5545-FW (#46400; START #46401/#46402, END #46404/#46405), the
  new `submit5545.sh fwread` step (`server/evidence/5545/fwread.py`, read only, 3 tests). Both jobs rc 0; neither
  command needed elevation. Laptop `20261217-204355-5f46`: profiles **Domain ON, Private OFF, Public OFF**; 318 inbound
  rules, 6 for copies, **none for `tb1-551mpk`** (the J3 host); `tb1-55` Block Private, `tb1` and `tb2` Allow Private
  (UDP and TCP each). oldpc `20261217-204354-4613`: profiles **Domain, Private, Public all ON**; 1436 inbound rules, 18
  for copies: **`tb2-551mpk` (the J3 joiner) Allow Private**, UDP and TCP; `tb2-551` and `tb1-551` Block Private;
  `tb2-55` and `tb1-55` Allow Private; `tb2` and `tb1` Block Public and Allow Private. All enabled; every rule is named
  for the game. Filtered rules in `server/evidence/5545/p1d/eighth/*-fwread-*.json`.
  **H1 verdict** `[L]`: **no block rule for either MP copy**. The joiner's EXE is allowed inbound on Private, and the
  host's EXE has no rule on a laptop whose firewall is off for Private and Public. Not read: which profile each
  machine's active network is in (`netsh advfirewall show currentprofile` was not among the granted commands). If the
  laptop's network were Domain, or oldpc's Public, a copy without a rule for that profile falls to the profile's
  default inbound action `[I]`. So H1 is unlikely but not closed; the next read is the current profile on both machines.
  **Current profile, read 20:56-20:58 EST** (5545-FW reopened, MC-B #46407; START #46410/#46411, END #46413/#46414;
  `submit5545.sh fwprofile` = `fwread.py --profile`, read only, 1 test): laptop `20261217-205551-86d9`, oldpc
  `20261217-205551-7807`, both rc 0. **The active profile is Private on both.** Laptop Private: State **OFF**. oldpc
  Private: State ON, `BlockInbound,AllowOutbound`, inbound notification on. All profiles on both: `BlockInbound,
  AllowOutbound`. **H1 closed** `[L]`: on the active profile the firewall filters neither copy's EXE (oldpc's
  `tb2-551mpk` has Allow Private UDP and TCP; the laptop's Private profile is off).
  That the laptop has no rule at all for `tb1-551mpk` also fits the laptop firewall being off where it is used
  (no alert raised, so no Cancel ever made a rule) `[I]`, and weakens the firewall-alert candidate of (B) below.
- **(B) The host's exit 6 in both retries** (read P1e's result below first: the same step failed there with INTERNET
  greyed, because the game was not connected to Steam) (MULTIPLAYER, STANDARD, INTERNET left no `Lua.log` line on `tb1-551mpk`,
  while ba02 passed the same steps at 19:26). Cause unknown `[I]`. Candidates: a box or Steam overlay notice still up
  from ba02's lobby or P2P session; the main menu in another state; or, by section 34's TRAP, the firewall alert for
  the copy's EXE path raised when ba02 first opened a listening socket (hosting), which outlives the game and sits over
  the window. Next offline items: `HOST_VISIBLE=1` for the host, the same as `JOIN_VISIBLE`, with a picture after each
  front-end click and the window record; and, for H2, the joiner's run_pair copies `net_connection_debug.log` and
  `Lua.log` once BEFORE the stop as well as after it, so the two can be compared.
  *Both done offline the same evening* `[C, unit tests]`: `HOST_VISIBLE=1` of `submit5545.sh` (uncloaked, unparked
  window and `C5_MP_PRESS_SHOTS=1`: run_pair takes a picture and a window record after every click, pair.json
  `press_views`; works on either side); and run_pair's `collect` now keeps the first collect's copies (before the
  stop, at the failure) in `inst-<copy>/logs/first-collect/` when it collects again after the stop. Tests tools/mp +
  5545: 264 passed.
- **(C) The next grant**: both machines, about 1 h 15. The firewall read jobs (about 5 min each, light), memprobes, one
  visible pair (L3 with `HOST_VISIBLE=1`, O5 with `JOIN_VISIBLE=1`, a new GAME), step g. If the firewall read shows block
  rules for the copies, J3 waits for the owner's firewall decision rather than another pair. (The firewall rules were
  read the same evening, above: no block rule for the MP copies, and the active profile is Private on both, so H1 is
  closed. What is left for the next grant is the visible pair and step g, about 1 h.) Step b's references for
  that grant are this grant's END lists: laptop `20261217-201751-86c3`, oldpc `20261217-203553-ebe7`.
- **(D) A side whose other side already failed** (ticket 5714, 2026-12-17, `[C]` unit tests only): O5 `-195336-6a31` waited out its 30 min peer wait after both hosts had failed (31 min lost); now `python -I tools/mp/run_pair.py --stop <JOB> --tb-host <oldpc|laptop> --by <you> --why "<why>" [--rel pair]` writes STOP into the running job's run folder (job5545's `out/pair`), and the run ends at its next poll through its own teardown (launcher's stop after the autosave held still, everything back by hash, exit 13); runbook 3.20a, `tools/mp/README.md`. TRAP found on the way `[C]` (read, not run): the runner's `ctl status` takes `--job JOB` (`remote/runner.py` ctl parser; `tbclient.wait` passes it so), while `tools/testbed/live.py` `job_state` passes the job positionally, which the parser refuses, so `job_state` always returns None (its `ready` loop never sees a finished job); `--stop` uses `--job`. 2026-12-18 (GAP 5714, `[C]` unit tests): the stop also ends the waits of `--route lan` (5741: the host's peer wait, the joiner's list and staging room), within one poll; not polled are only the up to 30 s for the staging screen after the host's NetRegister (`wait_lan_room`) and the wait for the host's save to hold still. The testbed form has not been run on a testbed yet.

**P1e, ninth start** (impl-5545, branch `task-5545-live9` from origin/main `bf1759e3c`, 2026-12-18 from 02:59 EST). Offline
part, from the two fetched jobs of P1d's first pair (`20261217-192312-ba02` host, `20261217-192454-8647` joiner):

- **Cause of J3's failed join** `[C]`: the joiner clicked beside the game. The list's first row is at 264 px on oldpc's
  1914 x 1051 client, run_pair clicked row and Join at 372 px (section 12.2, correction of 2026-12-18). P1d's visible
  picture of the empty list agrees `[L]`: its header line is at about 246 px and a row is 28 px high. That explains why
  neither log of the joiner has a line after the list. The host's Ready had the same fault: on the laptop's 1530 x 835
  UI it is at 207 px, not 380. Both are fixed in `tools/mp/pair/controls.py` before the pair.
- **The peer in the host's lobby was not oldpc** `[L]` (2026-12-18 03:47: the read-only account job says not the same for
  both of its connection requests; until then `[I]`), so an outsider from the public INTERNET list. The facts that
  pointed there first `[L]`: the host's `net_message_debug.log` shows a working two-way session with it (its NetRegister answer after 0.14 s,
  then NetPlayerInfo several times over 39 s); oldpc's own `net_message_debug.log` has no line after 19:26:47 and its
  EXE went on presenting 33 frames a second with no hitch; the same peer came again at 19:31:39, 1 min 43 s after
  oldpc's game had ended, and left after 23 s. So there was no one-sided link and no relay delay to explain.
- **H2 (logs not flushed before the stop) is unlikely** `[L]` for what it was to explain: in every fetched run the log
  files' write time equals the time of their last line, and run_pair reads both logs live.
- **The retry hosts (exit 6) never opened the list**: their fetched `net_connection_debug.log` is the first host's file,
  unchanged (same 3410 bytes, written 19:32:02) `[L]`. INTERNET was probably greyed, as in P1e's picture
  (below) `[I]`: the one picture each retry took is black (hidden window), and their `Lua.log` has the same 5189 bytes as P1e's.
- **A public lobby can be entered by anybody** `[C]`, and run_pair's host counted any peer as its joiner. Since this
  start `--role host` with `C5_MP_PEER_HASH` (submit5545.sh `PEER_HASH`) ends the run with exit 7, with Fill with AI and
  Ready not pressed, when a peer with another account connects. The expected account comes from the read-only job
  `submit5545.sh acctsame` as a salted hash. The hash, the salt and any peer's number or name stay out of git, the
  queue and research (MC-B's term: a hash of so short a number can be reversed when the salt is known).
- **5689 and the visible mode** `[C, launch.py]`: `--mode offscreen` now starts cloaked and lifts the cloak right after the
  main window exists and the park step; with `--park none` nothing is parked. The workstation alone keeps the cloak, so
  on the testbeds the pictures show the window. Each `press_views` record carries `window.cloaked`: check it is 0.

Live part (MC-B's TB_GRANT 5545-P1e #46858 (5545) / #46859 (0136); GRANT START laptop #46864 / #46865 03:10 EST; hard
ends 05:00 laptop, 05:15 oldpc). Jobs from branch `task-5545-live9`; outputs in `C:/c5-64bit-work/5545/live9/<job>/` (not
committed). A submit to the laptop takes 1 to 2.5 min before the job starts.

| job | machine | step | time (EST) | result |
|---|---|---|---|---|
| 20261218-031030-b4d9 | laptop | 0 memprobe | 03:13 | rc 0: free commit 21.53 GB (limit 31.83), kernel paged 4.16 GB, RTSS not running |
| 20261218-031339-7a9f | laptop | a runfiles-save `tb1-551mpk` | 03:15 | rc 0, fetched |
| 20261218-031548-e390 | laptop | b hashlist | 03:20 | rc 0; against `86c3`: 16193 files, added 0, removed 0, changed 0 |
| (gbeoff-list) | laptop | b2 | 03:21 | no `gbe-off` folder (restore-ij removed it on 12-17), so no move |
| 20261218-032137-ace5 | laptop | c convert | 03:23 | rc 0 |
| 20261218-033714-b55f | oldpc | a runfiles-save `tb2-551mpk` | 03:38 | rc 0, fetched |
| 20261218-033826-eed8 | oldpc | b hashlist | 03:41 | rc 0; against `ebe7`: 16278 files, added 0, removed 0, changed 0; no `gbe-off` folder |
| 20261218-034155-e252 | oldpc | c convert | 03:43 | rc 0 |
| 20261218-034339-33ac | oldpc | acctsame, read only | 03:45 | rc 0; the peers of 12-17: not the same |
| 20261218-034504-5781 / -0ecd | laptop / oldpc | fresh memprobes | 03:46 | 21.50 / 22.85 GB free commit, RTSS not running |
| 20261218-034811-e6fa | laptop | d `mp-host`, `Game-34de44`, visible | 03:49-03:52 | **exit 6** at INTERNET; everything put back; no lobby was listed, no joiner submitted |
| 20261218-035238-2950, -035547-8a4e, -035755-4a7c, -035911-14a1 | oldpc | g back, autosaves-back, runfiles-restore, hashlist | 03:53-04:01 | rc 0; end against step b: 16278 files, added 0, removed 0, changed 0 |
| 20261218-035411-307a, -035815-8cd7, -040006-31cb, -040310-ee7f, -040501-50c9 | laptop | g back, restore-ij, autosaves-back, runfiles-restore, hashlist | 03:54-04:08 | rc 0; end against step b: 16193 to 16211 files, added 18, removed 0, changed 19, all records of the one launch (`Logs\`, `cache\` databases, the launcher's links, `run\` records), as on 12-17; no EXE, DLL or option file |

- **`job5545.py` shows run_pair's lines in the job's log while it runs** `[C, unit test]` (`Follow`, 2026-12-18). Until then
  the job kept them to its end, so nobody could see from outside whether the host was in its lobby.
- **Never edit `submit5545.sh` while one of its submits still runs** `[L]`: bash reads the script as it goes; an edit at
  03:13 ended the first memprobe's submit call with a syntax error. The job itself was already sent and ended rc 0.
- **The game's own way to keep outsiders out** `[C, the screens' scripts]`: the set-up screen has the game's own "Private
  Game" box (`PrivateGameCheckbox`, `PreGame.SetPrivateGame`), and the lobby has a list type "friends". See the proposal below.

**Result of P1e: J3 is still NOT PROVED. The pair ended at the host's INTERNET button, because the game on the laptop was
not connected to Steam.**

- **What the host showed** `[L]` (pictures in the Visual Checks feed, 5545, laptop, 2026-12-18 03:51-03:52): the main
  menu; after MULTIPLAYER its screen with STANDARD, HOT SEAT, PITBOSS; after STANDARD the screen with INTERNET and LOCAL
  NETWORK; after INTERNET the same picture, byte for byte, with the tooltip "To play internet games, the game needs to be
  launched with Steam active and with an active internet connection." The window was uncloaked and on the screen
  (`cloaked` false in all three records). oldpc showed nothing: no game was started there.
- **Why the click did nothing** `[C]`: the game's `MultiplayerSelect.lua` disables INTERNET and sets that tooltip
  (`TXT_KEY_STEAM_CONNECTED_NO`) only while `Network.IsConnectedToSteam()` is false. The click point was right.
- **Why the game was not connected: not known.** The job checks only that `steam.exe` runs in the session; it did in all
  four host jobs, in the good one too.
  The read-only job `submit5545.sh j0` at 04:10 (`20261218-040904-2c9d`) says a Steam account is signed in: true `[L]`.
  Signed in is not online, so this does not settle it.
- **The copy's way of starting is not enough to explain it** `[L]`: ba02 (12-17, 19:25) and the three failed hosts (145a
  19:54, af0b 20:01, e6fa 12-18 03:50) have the same converted copy on Valve's `steam_api.dll`, the same launch
  command (e6fa with `--mode offscreen` added), the same start-up watch result (11.6 to 13.4 s) and the same 78 to 79 s to
  the main menu. ba02 reached Steam's lobby search at 19:26:46 and was still in its lobby at 19:32. So the copy can be
  connected as it is started, and something else changed between 19:32 and 19:54 on 12-17 and was still so at 03:51 `[I]`:
  the client's own connection is the first candidate (an
  account was signed in at 04:10). Not excluded: a client that is online while the
  game is refused; only a look at the client during such a run can separate the two.
- **Steam connection events on one clock**: none on either side in P1e. The host's `net_connection_debug.log` is still
  ba02's file (3410 bytes, 12-17 19:32:02), since the lobby list never opened; the joiner never ran.
- **H2 (first collect against the collect after the stop)** `[L]` host side only: `Lua.log`, `net_connection_debug.log` and
  `net_message_debug.log` have the same size and write time in both; only `shell_composite.log` grew (359,403 to 569,029
  bytes). Nothing was lost by the stop.
- **What closed the link in P1d**: nothing closed a link to oldpc, because there was none `[L]`. The 39 s session was the
  outsider's, who left.

**The gate that came out of it** (`tools/mp/pair/steamgate.py`, 2026-12-18) `[C, unit tests; not run live]`: on `--role host`
and `--role join` the copy's `MultiplayerSelect.lua` prints `vp64 run_pair: steam connected true|false` when the MULTIPLAYER
screen opens (changed after a backup, put back by hash, as the game's name is). On `false` the side ends there with one
plain message (exit 6 host, 7 join; `pair.json` `steam_connected`). The front end has no Lua channel of the DLL's to ask
through before that screen `[I]`, so it costs one click. `job5545.json` also records `steam_signed_in` (a record, no gate:
signed in is not online).

**Before any later pair:**

1. The laptop's Steam client has to be online. That is for its owner: no agent starts, signs in, switches or restarts it
   (D65, D202, D404).
2. Start the JOINER first. It proves its own connection at its first screen and then refreshes the list until the host's game
   shows (`--wait peer=` long enough for the host's start, 4 to 5 min). Submit the host only when the joiner's job log
   shows it at the list.
3. A lobby that outsiders cannot enter. **Proposal:** for pairs that test the game (turns, desyncs) use STANDARD, LOCAL
   NETWORK: both machines are in one home network and nothing is listed on the internet. For the one pair that must prove
   Steam's own transport use INTERNET with the set-up screen's "Private Game" box (`PrivateGameCheckbox`); the joiner then needs an
   invitation through Steam, so the owner would have to make the two accounts friends and accept it once. Neither form has
   been tried `[I]`; run_pair has no switch for either yet. The peer check (`PEER_HASH`) stays on in every form.

**Update 2026-12-18, grant 5545-S1: the two-client smoke passed on LOCAL NETWORK** `[L]`, point 3's first form: oldpc hosted, the laptop joined, both
played to turn 1 and went back by SHA-256, with the laptop's game still not connected to Steam ([mp-transport.md](../03-dll-engine-boundary/mp-transport.md)
6.3). Points 1 and 2 hold for INTERNET only; on LOCAL NETWORK the host starts first. The corrected clicks on the list's row, Join Game, Fill
with AI and Ready are proved live at 1914x1051 (oldpc, host) and at 3825x2087 with a 1530x834 interface (laptop, joiner).

**Next deciding test (INTERNET):** with the laptop's client seen online by its owner, one host run up to its first screen says `steam
connected true` or `false`. `true`: go on to the pair with the corrected clicks, which are still unproved live. `false` with the
client online: the fault is in how the copy is started, and the app's own Steam start is the thing to compare.
