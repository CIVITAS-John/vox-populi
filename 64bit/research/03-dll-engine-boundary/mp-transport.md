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

## 6. Not verified

- Anything in section 1, every stock number, and the pauses of 5, 20 and 90 s.
- That an unlogged slice costs one message in each direction (section 2).
- That VP 5.5.1 and 0.1b8 behave like 0.1b6h1 on VP 5.5.
