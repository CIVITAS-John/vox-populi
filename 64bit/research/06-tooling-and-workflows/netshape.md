# netshape: an imperfect network between two programs on one machine

Ticket 5427 (epic 5393, T2a), 2026-12-10. Design source: sections 5.2 and 5.3 of
[architect-2026-12-08-multiplayer-supported-epic.md](../07-architecture-decisions/architect-2026-12-08-multiplayer-supported-epic.md).
Everything here was tested with stand-in processes only, never with the game.

`tools/netshape/` is a relay on 127.0.0.1. Two programs each use one of the relay's ports as their peer's address; the
relay forwards UDP datagrams and TCP streams both ways and delays, loses, doubles, reorders, slows, stalls or cuts them
by a profile and a seed.

## 1. What it does not do

- **It shapes what the EXE's netcode sees (late, bursty, stalled, cut), not Steam's own transport.** Steam's
  retransmission, relays and time-outs are not reproduced.
- Whether a relay can stand between two game instances is ticket 5426's question and is open here.
- It works on 127.0.0.1 only. Any other address in a pair, `localhost` included, is refused.
- It needs no administrator rights, driver, firewall rule or system setting, and touches only its own sockets and its
  `--out` folder. It is Python's standard library, one process and one relay thread per pair of programs.

## 2. Use

```
python -I tools/netshape/netshape.py run --profile broadband --seed 7 --out <new folder> --pair-a 127.0.0.1:41001,127.0.0.1:27001 --pair-b 127.0.0.1:41002,127.0.0.1:27002 --control
python -I tools/netshape/netshape.py run --again <run folder or event log> --out <new folder> --pair-a ... --pair-b ...
python -I tools/netshape/netshape.py replay <run folder or event log>
python -I tools/netshape/netshape.py profiles [name or file.json ...]
```

A pair is `LISTEN,ENDPOINT`. In the example A's own port is 27001 and A is told that B is at 41001; B's own port is 27002
and B is told that A is at 41002. What A sends to 41001 reaches 27002 from port 41002. **Side A is the host in
`slow-upload`.** Datagrams must come from the configured endpoint port; others are ignored, counted as `stranger` in the
report and named once on standard error. `--protocols udp`, `tcp` or `udp+tcp` (default; both on the same port number).

For a script that drives it:

| Step | How |
|---|---|
| Start | `run ... --control`, standard input a pipe. Listen port 0 takes a free port |
| Ready | the line `NETSHAPE READY {json}` on standard output: `pid`, `a_listen`, `b_listen`, `protocols`, `profile`, `seed`. The ports are bound by then |
| Start a blackout on purpose | `--windows-start arm`, later the line `arm` on standard input: the windows of the profile count from there (without the option, from the first traffic) |
| Stop | the line `stop`. The end of standard input also stops it, so a relay does not outlive its driver. Without `--control`: Ctrl+C or `--max-seconds` (default 14400, always in force) |
| Report | the line `NETSHAPE REPORT {json}`, and `report.json` in the folder with the resolved profile added |

Exit codes: 0 done; 1 `replay` found a difference, or the relay failed; 2 bad argument, address, profile or log; 3 a
listen port is already in use. A refused start writes nothing.

## 3. Profiles

Files in `tools/netshape/profiles/`; the format is in the head of `ns_profile.py`. Values are the note's starting values
`[I]`; measurements replace them in the file, not in code. One direction has half of the round trip and half of its
jitter; loss applies to each direction.

| Profile | One way | Loss | Rate | Other |
|---|---|---|---|---|
| `none` | 0 | 0 | no limit | through the relay with nothing applied |
| `broadband` | 20 +/- 2.5 ms | 0.1 % | 20 Mbit/s | |
| `far` | 75 +/- 7.5 ms | 0.3 % | no limit | |
| `wifi-congested` | 30 +/- 5 ms, and for 5 % of the packets an exponential extra (mean 40 ms, cut at 115 ms) | 3 % in bursts: 0.5 % in the good state, 30 % in the bad one | 2 Mbit/s | 1 % reordered by 1 to 3 places; a stall of 2 to 5 s, on average 180 s after the last one |
| `slow-upload` | 30 +/- 5 ms | 0.5 % | A to B 1 Mbit/s, B to A no limit | |
| `blackout`, `blackout-90` | as `broadband` | 100 % for 20 s or 90 s | 20 Mbit/s | begins 30 s after the window clock's start |

Choices the note leaves open, all `[I]`: "long tail to 300 ms" is read as a round trip of at most 300 ms (150 ms one way);
a lost segment holds a stream for 250 ms (`far`: 350 ms); queues are 256 KB (1 MB where the delay is long or nothing is
applied).

**Bursts are counted in packets, not in milliseconds.** The bad state lasts 10 packets on average and the good one 108
(two-state Markov chain, one step per packet), which is the note's 200 ms at 50 packets/s. At another packet rate a burst
has another length in time. The reason is section 4: a burst in milliseconds would make a packet's loss depend on the
clock. When the game's packet rate is known, set `bad_packets` to 0.2 s times that rate and `good_packets` to 10.8 times
`bad_packets`.

## 4. What is fixed by the seed, and what is measured

The decision for packet n of a channel depends on the profile, the seed, the channel's name and n, and on nothing else:
no clock, no other channel, no size. Channels are `udp.a2b`, `udp.b2a`, and for each connection `tcp.a1.a2b` and
`tcp.a1.b2a` (the first connection A opened; `b1` is the first one B opened). For a stream, n counts segments of
`segment_bytes` (1460) by their place in the stream, so it does not matter how the bytes were cut into reads.

**Event logs, `events/<channel>.log`: no measured field.** The same seed, profile, `--max-seconds` and packets give the
same bytes. Six header lines (format, channel, seed, horizon = `--max-seconds`, the resolved profile as JSON, column
names), then one tab-separated line per packet:

| Log | Columns |
|---|---|
| `udp.*` | `n`; `size` (bytes, input); `state` (`G` good, `B` bad, `-` no burst model); `action` (`pass`, `lost`, `dup`, `reorder`, `reorder+dup`); `delay_us` (delay plus jitter); `distance` (places it is moved back, 0 = none) |
| `tcp.*` | `n`; `offset` of the segment's first byte; `state`; `action` (`pass`, `stall`, `reset`); `delay_us` (with the stall). Last line `end <total bytes>` when the sender closed its side |
| `windows.log` | `n`, `kind` (`stall`, `blackout`), `start_us`, `length_us`: the planned windows, counted from the window clock's start |

**`outcomes.log`: what happened, with measured times; it differs from run to run.** Columns `channel`, `n` (datagram) or
offset (stream), `size` (0 if not sent), `result`, `arrival_us`, `due_us`, `sent_us`, counted from the relay's start.
Results of datagrams: `sent`, `lost`, `blackout`, `queue-full`, `send-failed`, `unsent-at-stop`; of stream pieces: `sent`,
`end`; of a connection: `closed`, `reset`, `endpoint-refused`, `receiver-gone`, `open-at-stop`.

Three effects depend on when a packet arrives, so they are only in `outcomes.log`: a drop in a blackout, a drop at a full
queue, and waiting (rate, stall). The event line of such a packet says what would have happened to it otherwise.

Limits of the identity: connections are numbered in the order they were accepted; when a connection is reset or the relay
is stopped, how far the other channels got depends on time (the lines that exist are the same); a datagram the operating
system dropped before the relay read it shifts the numbers (the buffers are 4 MB).

`replay` takes the seed, the profile and the packets' sizes from each log, makes the decisions anew and compares the
bytes. `run --again` starts a live run with the seed and profile of an earlier one. Logs must keep their LF line ends: a
log checked out by git with CRLF is refused.

## 5. How packets are treated

Each direction has one bottleneck (rate and queue) that its datagrams and streams share; then comes the decision's delay.

- **Datagrams** keep their order: one with a long delay holds those behind it, so delays in dense traffic are longer than
  the drawn ones. A reordered datagram goes out right behind the `distance`-th datagram sent after it, or after
  `max_hold_ms` if too few follow. A copy goes out directly behind its original. A datagram that does not fit into the
  queue is dropped.
- **Streams** never lose or reorder bytes. A lost segment shows as a stall of `loss_stall_ms`. The relay stops reading
  while the queue is half full, so the sender feels the rate limit. `reset_p` and `reset_at_segments` reset both sides; no
  shipped profile uses them. The relay opens its own connection one delay after it accepted the other; the opener's
  `connect` itself returns at once, because the system's loopback completes it.
- **Windows** close the bottleneck: in a stall everything waits, in a blackout datagrams are dropped and streams wait.

The relay is one loop with a 1 ms high-resolution sleep. asyncio was not used: its clock on Windows steps by 15.6 ms
(`time.get_clock_info("monotonic")`, Python 3.11.5), more than the jitter of `broadband`.

Timing on the workstation, 2026-12-10, other jobs running, stand-ins, an indication and not a benchmark: `broadband`, 300
datagrams 6 ms apart, sent 0.07 ms (median), 0.17 ms (p95), 0.47 ms (maximum) after they were due; from one stand-in to the
other, median 0.77 ms more than the drawn delay. `none`, 400 datagrams of 1200 bytes 1 ms apart: 0.14 ms in the relay
(median), 0.18 ms (p95), 0.84 ms (maximum). So a native relay is not needed for these rates.

## 6. Tests

`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/netshape/tests -q`, 118 tests, 70 to 90 s (so start it through
`perf/quietlock/quietlock.py run`), no skips. No game, no rights.

- `test_netshape_schedule.py`: the distributions, on the decision engine with fixed seeds, so load and chance cannot
  fail them. Level 0.001 each. Delay and jitter: Kolmogorov-Smirnov, n = 50,000, critical D 0.0087, and a z test of the
  mean. Loss, duplicates, reorder rate and distance, stream stalls and resets: z test of the rate, n = 50,000 (bursts
  200,000, the state's share widened for its correlation). Burst lengths: z test of the mean and chi-square with 10
  degrees of freedom (critical 29.588). Random stalls: Kolmogorov-Smirnov on length and gap. One test shows that a
  profile with 5 % more jitter, or a 7.5 % tail for 5 %, is rejected. Rate, queue and windows are checked exactly.
- `test_netshape_relay.py`: the relay between two echo processes (`standin.py`). Which datagrams arrive, how often and in
  what order equals the schedule exactly; two runs at different paces give the same event logs byte for byte. Times: never
  early; median excess below 5 ms (n = 300); rate limit, stall, reset, blackout, missing endpoint, driver gone.
- `test_netshape_refusals.py`: bad profiles, ports in use, foreign addresses, damaged logs: message and exit code.
- The algorithm is pinned by a hash. Whoever changes it raises the format number in `ns_schedule.FORMAT`.

The tests end their children by closing their input, and by handle if that fails. Checked by hand on 2026-12-10: after a
failed test and after pytest itself was ended, none was left.
