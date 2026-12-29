# Multiplayer transport: what the EXE opens and sends in a network game

Ticket 5426 (epic 5393, T1), started 2026-12-10. **State: the offline part. No game has been run for this ticket yet.** The
numbers below come from logs that earlier two-human runs left behind, read again with `tools/mp/probe/`. Marks: `[L]`
read in the log of a live run, which is named; `[C]` source or static read, which is named; `[I]` inferred. How the test
instances reach each other is not described here (D356); the subject is what the EXE opens, sends and logs.

| Question of the ticket | State |
|---|---|
| 1. Endpoints, and can a relay on 127.0.0.1 stand between two instances | **open**: JOB 1 (2026-12-10) ended before the game started on run_pair's old server name, fixed on main since; the run is repeated on the next desk GO (section 1) |
| 2. Messages and bytes per phase | staging, launch, turn, turn end, exit: answered for three product games on VP 5.5 (section 3). Force Resync: one size known. A save, and any stock game: open |
| 3. M3, sync checks per turn end | product, turns 0 to 2 (Small) and the turn end 0 to 1 (Tiny): counts known, bytes not (section 4). Stock, turn 5 and a mid-game save: open |
| 4. Keep-alive and what a pause does | the EXE's own time-out is about 20 s of silence (section 5). The 5, 20 and 90 s pauses: open |

Runs used:

- **S8**: 2026-12-02 17:27-18:28 EST, ticket 5303, c5h-55-mpk host and c5h-55-mpk2 joiner on the workstation, VP 5.5 modpack
  form, EXE 26577625, 0.1b6h1 on both; Continents, Small, Quick, 2 humans and 4 AI, turns 0 to 3, INTERNET menu
  ([interfaces-and-traffic.md](interfaces-and-traffic.md)). Both games were hidden and frame-capped, and the joiner's
  drive was saturated, so S8's times are not typical. Counts and sizes do not depend on that.
- **5125 r2**: 2026-12-02, ticket 5125, the same pair ([multiplayer-missing-dlc.md](multiplayer-missing-dlc.md) 4.4). Its
  logs are no longer on disk; only the numbers written there are used.
- **0915**: 2026-11-29, ticket 0915, the same pair ([multiplayer-host-fog.md](multiplayer-host-fog.md) 4a).
- **P3 and P4** (read 2026-12-11 by the second implementer of 5426): ticket 5429's run_pair jobs 3 and 4, 2026-12-10
  14:20-14:28 and 14:34-14:46 EST, c5h-55-mpk host (player 0) and c5h-55-mpk2 joiner (player 1) on the workstation,
  installer 0.1b7h1 for VP 5.5 (SHA-256 b28b9ef0...), INTERNET menu, Tiny, 2 humans, turn 0 to turn 1, no order given,
  both `pair.json` exit 0. Their logs are kept in `C:/c5-64bit-work/5429/job3` and `job4` (`inst-*/logs/`; not in git).

## 1. Endpoints and the relay question

Not measured. `tools/mp/probe/endpoints.py watch` lists the UDP and TCP endpoints of the two instances' own processes over
time, and `links` names every TCP connection that joins the two processes directly. Two facts decide the question:

- with each instance given a relay's port as its peer's address, all traffic between the two must pass through the relay;
- no endpoint of one instance may be connected straight to the other. For UDP the operating system's table has no remote
  side, so there the relay's own packet counts are the evidence.

**How it is run**: `tools/mp/probe/relay_job.py run --out NEW --host NAME=DIR=PORT --join NAME=DIR=PORT --profile none
-- <run_pair's other arguments>` starts netshape on 127.0.0.1 with two free ports, runs `endpoints.py watch` over the
two instances, starts ticket 5429's `run_pair.py` through `relay_ports.py` (each instance's peer becomes a relay port), stops
the relay and writes `summary.json`. Its verdict is "yes" only if run_pair ended with 0, no TCP connection joins the two
instances directly, and the relay carried in each direction at least the bytes the sending EXE logged as sent: a direct UDP
path cannot be seen in the endpoint tables, but its bytes would be missing from the relay's count. 30 unit tests, with the
real relay and a stand-in for the games [C].

**JOB 1, 2026-12-10 14:49-14:53 EST** (c5h-551-mpk host, c5h-551-mpk2 joiner, F:, 0.1b8 for VP 5.5.1, Tiny to turn 5,
MC GO #38965) [L]: **no game started.** run_pair ended with exit 4 after 49 s at its install step: it checks for
`VP64/server.exe`, and 0.1b8 installs `VP64/VP64Server.exe` (D366,
[server-exe-name.md](../06-tooling-and-workflows/server-exe-name.md)); its earlier runs used 0.1b7h1, which has the old
name. The relay started and stopped cleanly and carried nothing. Everything was put back (verify --full ok on both, own
SHA-256 listings equal outside logs and set-dll's history record). run_pair needs the new name before the relay question
can be answered with the current release. **Fixed on main 2026-12-10** (440087116, lead-5393 in 5429's merge: `pair/flow.py`
`SERVER_NAMES = ("VP64Server.exe", "server.exe")`); the same single run waits for a new desk GO (2026-12-11: the owner
plays, HOLD #39025).

Known before the run: the EXE addresses its peer by account, not by address. Its `net_connection_debug.log` names each
peer as an account number in `P2P Session Request`, `Connection request`, `Connection response` and `FireWire Link
Created` lines, and holds no address or port [L, S8]. The server and the proxy open no socket
([release-driver.md](../06-tooling-and-workflows/release-driver.md)) [C, by that file].

## 2. How the EXE's messages travel

Read in both S8 logs [L] unless marked.

- **Log format.** `Net SEND (0, 1): size=S: [chunks=C:] Kind` names the receiving players, and the sender's own id in the
  list is a local copy. `Net SEND (queued) : size=S: Kind` names no receiver. `Net RECV (P) :Kind` has no size. The time is
  in seconds on the machine's clock, so the logs of two instances on one machine can be laid side by side.
- **Chunks of at most 1,200 bytes.** A larger message is cut: every chunk but the last is 1,200 bytes, and the chunk sizes
  add up to the logged `size`. Over the whole of S8 the host logged 27,775 bytes of chunked messages to the joiner in
  staging and 22,984 at the launch, and the joiner logged the same numbers as received chunks.
- **Bundles.** Staging and launch data go as `NetMessageBundle` (9 to 12 KB, 63 to 66 messages inside). The receiver logs
  the messages inside one by one, so received message counts are higher than sent ones.
- **Orders wait for a turn slice.** Moves, research, production and renames are `queued` and run on both machines after the
  next `NetTurnSlice` (32 bytes) that both players have confirmed (`count=2 / 2`). Chat, turn-end and barrier messages are
  sent at once.
- **Most slices are not in the log.** The slice counter rises between logged lines: 504 to 1304 in 57.2 s (14.0 per second),
  871 to 933 in 3.6 s (17.0 per second). It stood almost still (0.1 to 0.2 per second) while the joiner was not
  answering. [I] Each slice costs at least one 32-byte message in each direction, so a game at rest sends about 14 to 17
  small messages per second each way, not the 50 packets per second that `wifi-congested` of netshape assumes. A relay's
  packet count is needed to confirm it; the frame cap of S8 may also have lowered the rate.
- **The turn end is a fixed exchange**, the same seven messages from each machine: `NetTurnComplete`, `NetTurnAllComplete`,
  `NetLoopBarrier`, `NetRandomNumberGeneratorSyncCheck`, `NetLoopBarrierComplete`, then `NetAICivsProcessed` and
  `NetInitialAIProcessed` of the new turn. Each step waits for the other machine, so one slow machine or a late message
  holds both.

## 3. Messages and bytes per phase (S8, product) [L]

Command, for each machine: `python -I tools/mp/probe/netlog.py phases <net_message_debug.log> --me <player id>`. "Sent" is
what the log says went to the other machine, without the queued orders and the unlogged slices of section 2. Sizes are
the EXE's message sizes, without anything the layers below add.

| Phase | Host sent | Host queued | Joiner sent | Joiner queued |
|---|---|---|---|---|
| staging room, until the host's start | 8 messages, 28,045 bytes | 0 | 4, 1,138 | 0 |
| launch, until both have loaded | 10, 23,200 | 0 | 4, 116 | 0 |
| the first turn's start | 3, 552 | 0 | 3, 552 | 0 |
| turn 0, played (7 orders and a chat line each) | 7, 253 | 7, 330 | 11, 381 | 7, 330 |
| each of the three turn ends | 7, 245 | 0 | 7, 245 | 0 |
| turns 1, 2 and 3 without an order | 0 | 0 | 0 | 0 |

**P3 and P4, Tiny, 0.1b7h1** [L, `netlog.py phases` on each machine's log, 2026-12-11]: the same exchange, with the
same sizes where the content does not depend on the map. P3 and P4 agree to the message; where their bytes differ both are given.

| Phase | Host sent | Joiner sent | Joiner received as chunks |
|---|---|---|---|
| staging room | 8 messages, 28,045 bytes | 4, 1,138 | 24 chunks, 27,775 bytes |
| launch | 10, 23,174 (P3) / 23,224 (P4) | 4, 116 | 21 chunks, 22,958 / 23,008 |
| the first turn's start | 3, 552 | 3, 552 | 0 |
| turn 0, played (no order) | 0 | 0 | 0 |
| the turn end 0 to 1 | 7, 245 | 7, 245 | 0 |
| exit (`NetCloseConnection`, 32 bytes each) | 2, 64 | 1, 32 | 0 |

- **The staging room's size does not depend on the map**: 28,045 bytes from the host on Small (S8) and on Tiny (P3, P4). The
  launch's 23,174 to 23,224 bytes differ by tens of bytes between runs of one setup, so they carry something of the game
  (names, seeds) rather than the map [I].
- **No `NetTurnSlice` line** is in P3's or P4's logs (0 of 481 lines on the host, 0 of 524 on the joiner, in each run): with no order queued no slice
  is logged, which fits section 2 [L].
- **The turn-end phase's wall time is mostly the new turn's AI**, not the exchange: in P4 the seven messages took 1.5 s
  (328354.3 to 328355.8) and the `NetInitialAIProcessed` of turn 1 came 51.3 s later; P3's whole phase took 3.2 s. The
  machine was shared with other work, so neither time is typical [L for the times].
- **Force Resync** (5125 r2): the host's save goes out as one `NetForceResync` of 217,779 bytes in 182 chunks, on a Small map
  at turn 0 [L, by that file]. It grows with the save.
- **A save**: open. No message kind in S8 belongs to the autosave at a turn's start [L for S8], so a save probably sends
  nothing [I].

## 4. M3: sync checks per turn end

M3 is the measurement of
[design-2026-12-08-mp-real-sync-checks.md](../07-architecture-decisions/design-2026-12-08-mp-real-sync-checks.md) section 8.

**Product, S8, the three turn ends of turns 0 to 2 together** [L, `unserved` rows of both `server-report.txt`]: what the DLL
asked the EXE to send and the server did not pass on.

| Kind | Host (its own objects and the AI players') | Joiner (its own objects) |
|---|---|---|
| city | 35 | 3 |
| player | 53 | 3 |
| unit | 84 | 4 |
| all | 172, about 57 per turn end | 10, about 3 per turn end |

**Product, P3 and P4, Tiny, the one turn end 0 to 1** [L, `unserved` rows of the four `server-report.txt`, identical
in both runs]: host 11 player and 25 unit sync checks (36), joiner 1 player and 3 unit (4); no city yet, so no city check.

The report counts calls, not bytes, and only for the whole run. What does travel on the product is one
`NetRandomNumberGeneratorSyncCheck` of 49 bytes per machine and turn end.

Open: bytes per kind; a stock game, where these messages are sent and `netlog.py` reads their sizes per turn end; turn 5;
a mid-game save.

## 5. Keep-alive and time-out

- **The EXE ends a connection after about 20 s of silence** [L, the host's `net_transport_debug.log`, file time 2026-11-29
  08:26, 0915]. Three lines: a keep-alive "on connection approaching timeout" at 14.59 s of silence, a second one 5.0 s
  later at 19.59 s, and the time-out 0.42 s after that, which makes 20.01 s. One event on one machine. Why the joiner was
  silent is not recorded; the arm ended at about that time, so it had probably been stopped [I].
- **The file gets a line only when a connection goes quiet.** The copy taken from c5h-55-mpk on 2026-12-10 still has the date
  of 2026-11-29, so S8 on the same instance wrote nothing to it [L].
- **The time-out is off while a game loads.** Both machines log `setTimeoutCheck(false)` at the host's start and
  `setTimeoutCheck(true)` when every player has loaded (310 s later in S8) [L for the lines, I for their meaning].
- **A joiner that does not answer for half a minute is not dropped by that alone.** In S8 the joiner logged nothing from
  444069.4 to 444100.8 s and the game went on [L]. [I] Something below the game's main loop still answered.

What this means for netshape's profiles [I]: `blackout` (20 s) lies on the limit, so it can end either way; 5 s should
pass, and 90 s should drop the player. The live pauses decide it.

## 6. The LOCAL NETWORK route against the INTERNET route (2026-12-18)

Read by lead-5393 in the front-end scripts of a VP 5.5.1 modpack test copy (`c5h-551-mpk`: `MultiplayerSelect.lua`,
`Lobby.lua`, `MPGameSetupScreen.lua`, `JoiningRoom.lua`, the modpack's `StagingRoom.lua` and `.xml`) [C, the scripts]. What the EXE does
below these calls was not read.

| | INTERNET | LOCAL NETWORK |
|---|---|---|
| menu button | greyed while `Network.IsConnectedToSteam()` is false | never greyed by a script |
| game type, defaults | network multiplayer, `ResetMultiplayerOptions()` | the same two calls |
| lobby, list | `InitInternetLobby`, `RefreshInternetGameList` | `InitLanLobby`, `RefreshLANGameList` |
| host | `HostInternetGame` | `HostLANGame` |
| join | `JoinMultiplayerGame(serverID)` | the same call |
| "Private Game" box, Invite button | shown | hidden |
| content and version refusals | `JoiningRoom.lua`: missing DLC or mods, `PlayerVersionMismatchEvent` | the same handlers, no branch by route |

- **The checks a player sees are the same** [C, the scripts]; that the EXE raises them alike on both routes is [I]. Neither route
  compares a hash of the mods or of VP64's build in these scripts: that is the setup fingerprint's work (T6a).
- **LOCAL NETWORK does not need the menu's Steam connection** [C]. Whether the EXE can host and join there while the Steam client
  is offline is not known [I]; by its imports its LAN games use Steam's game-server interfaces
  (`multi-client-on-one-machine.md` 5.3), so a running client stays a premise. **Seen 2026-12-18** [L, 6.2]: the laptop's game
  said it was not connected to Steam and its LOCAL NETWORK staging room still opened; whether others can see such a game is open.
  **A joiner does not need it** [L, 6.3]: the same laptop, again `connected to Steam false`, found oldpc's game, joined and played turn 1.
- **Not on the public list** [I]: the host calls `HostLANGame` and the joiner `RefreshLANGameList`. Not measured. For a standard
  LAN game `Lobby.lua` still calls `SetMultiplayerGameListType(LIST_LOBBIES, SEARCH_INTERNET)`, so the name of the call does not prove it.
- **It works between two machines with oldpc as the host** [L, 6.3, 2026-12-18] (corrected; this line read "It has never worked here").
  With the laptop as the host the joiner did not see the game (6.2); two tries between two copies on one machine ended in `JoinRoomFailed ... Error Code: 0`
  (`mp-fault-causes.md` MP6, ticket 5446), not on Valve's `steam_api.dll`.
- **Between oldpc and the laptop** the firewall blocks neither copy on the active profile and oldpc reaches the laptop over the
  home network [L, `multi-client-on-one-machine.md` 13.14 and `quiet-testbed.md`]; that the game's LAN search passes their
  Wi-Fi is [I].
- **Click points** [L at 2554x1411, 0864 and 0915; C, the layout files, 5741]: both follow the window height. LOCAL NETWORK: the
  panel hangs 32 px under the centre, its 45 px buttons start 54 px under its top. The install has two such screens: the
  base game's panel is 480 px high (the button's middle 86 px above the centre), the first expansion's 504 px (98 px). The
  game showed the 480 px one on a VP 5.5.1 modpack copy [L, the picture of job `20261218-060513-93ca`]; run_pair clicks 92 px
  above, inside both, and the click opened LOCAL NETWORK on both machines [L]. Fill with AI is the third
  button of the bottom row, 50 px left of the centre and 32 px above the bottom edge; on INTERNET the Invite button stands
  before it and it is 107 px right.
- A LOCAL NETWORK pair proves nothing about Steam's lobby list, its peer-to-peer link or NAT.

### 6.1 A two-machine pair on LOCAL NETWORK: what run_pair waits for (ticket 5741, 2026-12-18; run live as a whole in 6.3)

`run_pair.py --role host|join --route lan` (the default stays `internet`). No step waits for a line of `net_connection_debug.log`:
on LAN the host's holds only the list's `GAMELISTUPDATE_CLEAR` and `_COMPLETE`, no `I am also the host` [L, 6.2].

| Step | Sign | Where it comes from | Seen live? |
|---|---|---|---|
| the MULTIPLAYER screen is open | `vp64 run_pair: steam connected true or false` in `Lua.log` | our print in the copy's `MultiplayerSelect.lua` | yes, both answers (6.2, 6.3) |
| the host's game is named | `vp64 run_pair: game name N` | our print in `MPGameSetupScreen.lua`, the line before `HostLANGame` | on both routes |
| the host's lobby is up | the host's own `Net RECV (0) :NetRegister` in `net_message_debug.log` | the EXE | on INTERNET (5545, 12-17, 0.17 s before `I am also the host`) and on LAN (6.2) |
| the joiner sees the game | `vp64 run_pair: listing N 1 of M` | our print in `Lobby.lua` | on LAN `1 of 1` (6.3), `0 of 0` (6.2); on INTERNET not between two machines |
| a joiner is in the room, on the host | `Net RECV (1) :NetRegister` (any id but 0) | the EXE | on INTERNET with a stranger (5545, 12-17); on LAN (6.3) |
| the joiner is in the room, on the joiner | `Net RECV (0) :NetRegister` after Join Game | the EXE | on LAN, 0.08 s after the joining screen opened (6.3) |
| the joiner's staging screen | `vp64 run_pair: join connection complete`, waited for 30 s at most, then Ready anyway | our print in `JoiningRoom.lua` | yes, 1.4 s after the joining screen opened (6.3) |
| both are in the game, the turn | the Lua channel: network game, active turn, turn number | as on INTERNET | one machine (5429); between two (6.3) |
| the joiner has left | the host's game counts 0 other connected humans (`Network.IsPlayerConnected`), or `Connection closed with` | the game's Lua | yes, 18 s after turn 1 (6.3) |

- **A missing NetRegister fails the step and is no proof that the lobby or the join failed** (lead-5393's decision): the picture and
  both logs decide. The INTERNET lines are counted if they come (pair.json `lan.signs`), so the first run shows the LAN form.
- **Who entered** [C]: a connection request with a readable account that is not the expected one ends the host, as on INTERNET.
  More peers than expected end it too. One that cannot be read is counted (`lan.peer_requests`), its form kept without its content
  (`lan.unreadable_forms`), and the run goes on; the peer counts as the joiner only when the
  joiner's own run was in the staging room, which `twomachine.py` checks (exit 43 otherwise, and when the two routes differ).
- **The Steam answer** is recorded on both sides and ends only an INTERNET run.

**What a failed join leaves** (for ticket 5446). The game has four ways to end a join, and three of them show the same popup
text, "Error joining multiplayer session." [C, `JoiningRoom.lua`]: the room could not be joined (with an error number; only
"missing resources" and "room full" have texts of their own), the connection to the host failed, the game was abandoned (kicked
and full have their own texts), a version mismatch (own text). So the popup alone cannot tell which it was. On `--route lan` the copy's `JoiningRoom.lua` prints each event
(pair/lantrace.py, changed and put back by hash); the side ends about 2 s after the first bad one, with nothing more pressed,
and pair.json holds `lan.join_error` (event, popup, the `JoinRoomFailed` line, seconds since the joining screen
opened on Join Game's click: `Lua.log` and the network logs share one clock [L, 5545's host logs]), `lan.join_events`, and
`lan.net_state`: the game's open ports and the adapters' kind and speed at the main menu, with the lobby up or before Join Game, and at the
failure. `inst-<copy>/endpoints.jsonl` has every port of the game that opened or closed, twice a second. No address, account or
name is written into these; the logs themselves hold names and stay in the job folders.

### 6.2 The first LOCAL NETWORK pair between two machines: the joiner saw no game (2026-12-18)

TB_GRANT 5741-L1, one try, the 0.1b8h2 product on VP 5.5.1 (modpack copies), Valve's `steam_api.dll`, both windows visible. Host:
laptop `tb1-551mpk`, job `20261218-060048-574c`; joiner: oldpc `tb2-551mpk`, job `20261218-060513-93ca`.

- **The host was up** [L]: its game was named, its own NetRegister came 0.016 s later, and its picture shows the staging room with
  that name. From then to the end, 15 min, its game held UDP ports **62056 and 62900** and 27 ports of the ephemeral range open.
- **The joiner asked and got nothing** [L]: LOCAL NETWORK GAMES was open and its list empty, `0 of 0`, on all 18 requests over 7 min.
  For each request the game opens one ephemeral UDP port, keeps it about 2 s and writes `GAMELISTUPDATE_COMPLETE` 2.0 s after `_CLEAR`.
  Between requests it has no UDP port.
- **So nobody joined**: the host counted no peer and logged no connection request; oldpc was never in a room, by its own log [L].
  MP6's `JoinRoomFailed` was not reached, so this run says nothing about it.
- The host's game said `connected to Steam false`, the joiner's `true` [L]. The firewall is no candidate by the read of 2026-12-17
  (`multi-client-on-one-machine.md` 13.14); it was not read again.

**The cause is not proven; the first suspect is oldpc's adapter choice** (UDP test below; corrected 2026-12-18, this read "none
tested"). The candidates: (a) the search does not reach the laptop, because it leaves oldpc by another adapter than the Wi-Fi: likely
[I]; that the access point does not pass broadcasts is out [L]; (b) the search arrives and the host does not answer, because its game is
not connected to Steam: not tested; (c) the search goes to other ports than the host's two: **out** [L, 6.3: a host holding the same two
ports was found]. On one machine the list did show the game (0864), but with another `steam_api.dll`.

**UDP test without a game** (ticket 5744, TB_GRANT 5744-U1, 2026-12-18 06:52-07:00 EST; our own program, 50 packets per kind and port;
`server/evidence/5744/`, the meaning of each outcome committed before the first packet).

| sent as | oldpc to laptop, five ports, two runs of 250 | laptop to oldpc, one port, one run of 50 |
|---|---|---|
| limited broadcast, unbound socket | **0 and 0** | 39 |
| limited broadcast, bound to the Wi-Fi's address | 247 and 238 | 32 |
| limited broadcast, bound to either of oldpc's other two adapters | 0 and 0 each | (the laptop has only its Wi-Fi) |
| the Wi-Fi subnet's broadcast | 246 and 246 | 41 |
| the other machine's address (the control) | 246 and 244 | 50 |

- **Why the plain broadcast is lost on oldpc** [L]: three adapters are up: the Wi-Fi, one with a link-local address and one in another
  private /24 without a gateway. `route print -4` has a line for 255.255.255.255 on each, the two others at metric 281, the Wi-Fi at 311;
  the lower wins. Windows gave the unbound socket the address of the private /24 one, and the Wi-Fi counted no broadcast byte out.
- **The home network passes broadcasts both ways** [L], with about a quarter lost from the laptop to oldpc (112 of 150 arrived; not explained).
- **62056 and 62900 are as open as the other ports** (47440, 27015, 27031) [L]; the laptop's answers came back to oldpc's sending port.
- **The game's 18 searches each used a UDP socket on 0.0.0.0** [L, 5741's `endpoints.jsonl`], the form of the unbound kind.
- **Not shown**: where the game sends. A socket on 0.0.0.0 can also send to the Wi-Fi subnet's broadcast, and that arrives. Nor
  anything on (b), on the port the search asks, or on the join after the list.

**The next pair: swap the roles**, oldpc hosts and the laptop joins (run the same day and passed: 6.3). The laptop has one adapter, and its plain broadcast reaches
oldpc [L]; oldpc's game was the one connected to Steam (above), and its firewall allows `tb2-551mpk` inbound on the active
profile [L, read again 2026-12-18]. That takes (a) and (b) out with no setting changed. Beside it, `lanudp.py listen` on oldpc
records the Wi-Fi's incoming broadcast bytes per second: a burst at the joiner's requests means the search arrived, and an empty list then
points at the host's answer or at (c). The laptop's Steam client (5742) is not needed for the list by this reasoning (nor for the
join: 6.3).

Commands, under a grant, from the worktree root, about 1 min a direction (the listener ends itself):
`GRANT=.. HOST=oldpc|laptop bash server/evidence/5744/submit5744.sh survey` (read only), then `... HOST=laptop ... listen 47440,62056,62900`
and, once its log says `listening`, `... HOST=oldpc ... send 47440,62056,62900`. To listen on oldpc use port 27031 only: an existing rule
lets any program receive there, and none names the testbed's Python.

### 6.3 The roles swapped: oldpc hosts, the laptop joins, both play turn 1 (2026-12-18)

TB_GRANT 5545-S1, one try, the product, copies and library of 6.2, both windows visible. Host: oldpc `tb2-551mpk`, job
`20261218-073720-8084`; joiner: laptop `tb1-551mpk`, job `20261218-074018-0997`. Both exit 0, `twomachine.py` PASS on `gamesigns`.
The meaning of each outcome was committed before the host started (`server/evidence/5545/acceptance.txt`, S2: outcome A).

| Step [L] | Host (oldpc) | Joiner (laptop) |
|---|---|---|
| the game's Steam connection | true | **false** |
| the list | - | 3 searches: 1 of 1 after 0.16 s, 0 of 0, 1 of 1 after 0.11 s |
| the join | its log has the joiner's NetRegister, no request line | joining screen, host connected 0.09 s later, complete 1.4 s later |
| Ready, start | Fill with AI and Ready pressed, countdown seen | Ready pressed, countdown seen |
| in the game, then turn 1 | 25 s after Ready, then 70 s | 26 s, then 68 s (both sent the end of turn twice) |
| the end | saw the joiner leave after 18 s, left by the game's own exit | left first by the game's own exit |

- **Ports** [L]: the host held UDP **62056 and 62900** from its lobby to its exit and no other; each search of the joiner used one ephemeral UDP
  port for 2 s; from Join Game on the joiner held 62056. The host names itself `0.0.0.0:62056` in its introduction to the joiner.
- **What a search is on the wire** [L, the adapters' counters four times a second, `server/evidence/5545/swap/`]: the laptop sent exactly 100
  broadcast packets of 50 bytes within a quarter second at each of the 3 searches, and broadcast in no other reading but one of the 10 min.
  oldpc's Wi-Fi counted 98, about 93 and 98 of them, and its UDP counter "no such port" rose by 96, 92 and 96 in the same seconds.
  So two of the packets found an open port in the first and third search, one or two in the second, which stayed empty. That the
  hundred are 100 different ports, the host's two among them, is [I].
- **So the game's search is a broadcast** [L], which fits candidate (a) of 6.2: oldpc's plain broadcasts leave by another adapter. It does
  not prove it: oldpc's own searches were not counted. Candidate (c) is out [L]. Candidate (b), a host not connected to Steam that
  does not answer, is still open: here the host was connected.
- **One of three searches found nothing** although about 93 of its 100 packets arrived: one empty list is no proof that a game is not
  there. Refresh again. Whether the question or the answer was lost is not known.
- **`JoinRoomFailed` (MP6, ticket 5446) did not occur** in this one join between two machines on Valve's library.
- **Who entered** [L]: on LAN the host logs no connection request, so the account check had nothing to compare. The game's name, the
  joiner's own log and the count of one peer agree.
- **Firewall** [L, read before the pair]: oldpc's active profile is Private, on; an inbound rule "Sid Meier's Civilization V" (Allow, Private, UDP
  and TCP, any port) names `tb2-551mpk`'s EXE. Nothing was changed, and no prompt shows in the pictures of the game's window.
- **The two turn-1 autosaves are not byte-equal** [L], read for information only: the pregame part has 14,233 and 13,950 bytes; the body has the same
  length and 13,347 differing bytes in 5,057 runs outside `savediff`'s masks, most of 1 to 4 bytes. The game itself reported no
  out-of-sync and no random-number mismatch. This is `savediff`'s first use between two machines; every one is
  named since 5749: local or never-set fields, no sign of a desync ([mp-oracles.md](mp-oracles.md) 2.9). `stats.db` was not collected, so nothing is said about it.

**For players** [I, from 6.2 and 6.3]: on a computer with several network adapters (VPN, virtual machines, a second cable) a LOCAL NETWORK list can stay empty
because the search leaves by the wrong one; let that computer host and the other one join.

**For a two-machine test**: oldpc hosts, the laptop joins. Commands: runbook 3.20g. If the joiner fails, `submit5545.sh stop-pair` ends
the waiting host through run_pair's own stop file (not needed and so not run live).

## 7. Not verified

- 6.3 is one game of one turn: nothing about a longer game, a third player, INTERNET, or oldpc as the LAN joiner.
- Anything in section 1, every stock number, and the pauses of 5, 20 and 90 s.
- That an unlogged slice costs one message in each direction (section 2).
- That VP 5.5.1 and 0.1b8 behave like 0.1b6h1 on VP 5.5.
