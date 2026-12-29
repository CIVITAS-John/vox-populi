# IPC design and measurements

What a cross-process call costs between a 32-bit client (the proxy DLL in the EXE) and a 64-bit server, and what the
measured boundary traffic would cost over it.

## 1. The microbenchmark (2026-11-08 23:17-23:32)

| Item | Value |
|---|---|
| Machine | Intel Core i9-13900KS: 8 P-cores with HT (logical 0-15), 16 E-cores (logical 16-31); 24 cores / 32 threads |
| OS / power plan | Windows 11 Home 10.0.26100, "Bitsum Highest Performance" |
| TSC | invariant, 3187.2 ticks/us, calibrated against QPC |
| Game | Civ V not running (checked before each run) |
| Bitness | verified at run time: client `sizeof(void*)` = 4, `server.exe` = 8, `server32.exe` = 4, written into the shared section by the server; section layout size checked equal |
| Transport | named section `Local\IpcBench` (`CreateFileMapping`), request and response each on their own 64-byte line; server returns a0+1 |
| Timing | `rdtsc` (lfence-fenced) around write-request -> publish -> wait -> read/verify |
| Volume | 10,000-call warm-up, then 1,000,000 calls (batches: 10,000 x N=100, 1,000 x N=1000); all results verified, 0 failures; two full passes |
| Pinned | client on logical 2, server on logical 4 (two different P-cores) |

Modes:

- **spin**: both sides busy-wait on the flag. Keeps one core busy on each side.
- **event**: one `SetEvent` + one blocking `WaitForSingleObject` per direction, every call.
- **hybrid**: spin 2000 x `_mm_pause`, then flag + event (Dekker handshake with `InterlockedExchange`).
- **batch**: N requests published under one spin flag or one event.

### Results (us, `pass1 / pass2`)

| Config | N | median | p90 | p99 | p99.9 | max | mean (rdtsc) | per-call median | blocked waits c/s |
|---|---|---|---|---|---|---|---|---|---|
| fnptr (same process, reference) | 1 | 0.040 / 0.040 | 0.041 / 0.041 | 0.041 / 0.041 | 0.044 / 0.048 | 190 / 156 | 0.038 / 0.039 | | 0/0 |
| inproc_spin_pinned | 1 | 0.197 / 0.200 | 0.237 / 0.203 | 0.277 / 0.281 | 0.740 / 0.489 | 5757 / 849 | 0.232 / 0.226 | | 0/0 |
| inproc_spin_unpinned | 1 | 0.221 / 0.281 | 0.306 / 0.311 | 0.332 / 0.331 | 0.450 / 0.460 | 193 / 302 | 0.251 / 0.272 | | 0/0 |
| spin_both_pinned | 1 | 0.204 / 0.183 | 0.208 / 0.186 | 0.286 / 0.245 | 0.649 / 0.607 | 1518 / 717 | 0.238 / 0.203 | | 0/0 |
| spin_server_pinned | 1 | 0.226 / 0.228 | 0.233 / 0.246 | 0.297 / 0.307 | 0.567 / 0.554 | 390 / 1448 | 0.227 / 0.260 | | 0/0 |
| spin_unpinned | 1 | 0.209 / 0.227 | 0.284 / 0.312 | 0.311 / 0.339 | 0.443 / 0.456 | 213 / 195 | 0.234 / 0.255 | | 0/0 |
| spin_smt_sibling (logical 2/3, shared L1) | 1 | 0.092 / 0.092 | 0.094 / 0.094 | 0.096 / 0.097 | 0.157 / 0.157 | 1300 / 753 | 0.105 / 0.104 | | 0/0 |
| event_unpinned | 1 | 13.162 / 13.242 | 16.940 / 16.570 | 36.396 / 34.792 | 186.408 / 184.019 | 473 / 666 | 13.665 / 13.628 | | 0/0 |
| event_pinned | 1 | 12.765 / 12.820 | 29.338 / 24.645 | 607.856 / 548.377 | 3690.008 / 3553.717 | 26619 / 31363 | 43.953 / 40.207 | | 0/0 |
| hybrid_unpinned | 1 | 0.235 / 0.211 | 0.304 / 0.288 | 0.323 / 0.327 | 0.510 / 0.552 | 217 / 215 | 0.255 / 0.232 | | 7/21, 8/12 |
| hybrid_pinned | 1 | 0.213 / 0.215 | 0.218 / 0.220 | 0.315 / 0.299 | 0.610 / 0.628 | 547 / 1083 | 0.234 / 0.237 | | 3/40, 8/42 |
| hybrid_gap200 (200 us busy gap, 100,000 calls) | 1 | 7.426 / 7.344 | 12.676 / 12.614 | 135.921 / 138.496 | 201.439 / 199.874 | 574 / 735 | 11.687 / 11.700 | | 1666/100887, 1724/100897 |
| batch100_spin | 100 | 0.719 / 0.700 | 0.805 / 0.762 | 1.010 / 0.931 | 6.393 / 2.877 | 66 / 18 | 0.745 / 0.710 | 0.0072 / 0.0070 | 0/0 |
| batch100_event | 100 | 9.668 / 9.591 | 16.510 / 16.460 | 33.160 / 32.529 | 190.231 / 183.699 | 224 / 220 | 11.699 / 11.721 | 0.0967 / 0.0959 | 0/0 |
| batch1000_spin | 1000 | 4.094 / 4.189 | 4.280 / 4.678 | 5.391 / 8.612 | 12.043 / 47.051 | 31 / 152 | 4.200 / 4.595 | 0.0041 / 0.0042 | 0/0 |
| batch1000_event | 1000 | 10.945 / 11.246 | 17.437 / 19.355 | 43.923 / 33.416 | 134.971 / 166.989 | 137 / 185 | 13.287 / 13.585 | 0.0109 / 0.0112 | 0/0 |
| batch100_spin_pinned | 100 | 0.816 / 0.787 | 0.923 / 0.868 | 1.005 / 0.970 | 19.688 / 20.461 | 189 / 210 | 0.897 / 0.888 | 0.0082 / 0.0079 | 0/0 |
| batch1000_spin_pinned | 1000 | 4.046 / 4.146 | 4.693 / 4.355 | 5.877 / 4.773 | 8.221 / 9.002 | 14 / 13 | 4.171 / 4.191 | 0.0040 / 0.0042 | 0/0 |
| srv32_spin_unpinned (32-bit server) | 1 | 0.233 / 0.232 | 0.312 / 0.304 | 0.335 / 0.341 | 0.502 / 0.505 | 255 / 216 | 0.261 / 0.256 | | 0/0 |
| srv32_event_unpinned (32-bit server) | 1 | 13.213 / 13.236 | 16.946 / 16.863 | 35.670 / 35.236 | 187.012 / 185.139 | 597 / 720 | 13.893 / 13.948 | | 0/0 |

fnptr without a per-call timer: 2.59 / 2.64 ns per call (the fnptr row above is dominated by the rdtsc pair).

Summary as REPORT.md states it:

| Mode | Median | p99 | p99.9 |
|---|---|---|---|
| direct function pointer, same process | 0.04 | - | - |
| spin, unpinned | 0.21-0.23 | 0.31-0.34 | 0.45 |
| spin, pinned | 0.18-0.20 | 0.25-0.29 | 0.61-0.65 |
| spin, hyperthread siblings | 0.092 | 0.097 | 0.157 |
| event, unpinned | 13.2 | 35-36 | 185 |
| hybrid, back-to-back | 0.21-0.24 | 0.32 | 0.51-0.55 |
| hybrid, 200 us idle gaps | 7.4 | 136-138 | 200 |
| batch of 100, spin flag | 0.70-0.72 per batch (7 ns per call) | 0.93-1.01 | - |
| batch of 1000, spin flag | 4.1-4.2 per batch (4 ns per call) | 5.4-8.6 | - |
| batch of 100 / 1000, event | 9.6 / 11.0 per batch (96 / 11 ns per call) | 33 / 34-44 | - |

Observations from the notes:

- Server bitness makes no measurable difference (srv32 rows).
- Hybrid back-to-back never sleeps, so it equals spin; with 200 us gaps the server blocks on every call and the median
  (7.4 us) is one event wake-up.
- Pinned event mode has very bad tails (p99 ~0.6 ms, mean 40+ us): a pinned thread waits for its specific core. Unpinned
  is the realistic event number.
- Spinning keeps one core busy on each side.

## 2. Projection onto the measured traffic

Modes (REPORT.md section 5):

- **(i)** every crossing synchronous.
- **(ii)** notifications, commands and `Destroy` batched; everything that returns a value synchronous; lock plumbing removed.
- **(ii')** as (ii) with ID handles resolved on the client, so lifetime and static-handle calls disappear.
- **(iii)** everything batched into one flush per frame (only works with a client-side read cache).

### Per frame, UI thread

| Scenario | fps | (i) calls | (ii) calls | (ii') calls | (i) spin / event | (ii) spin / event | (ii') spin / event | (iii) spin / event |
|---|---|---|---|---|---|---|---|---|
| a idle | 155.8 | 1,286 | 507 | 205 | 270 us / 17.0 ms | 107 us / 6.7 ms | 43 us / 2.70 ms | 10.0 us / 22.5 us |
| b pan/zoom | 153.7 | 1,930 | 975 | 557 | 405 us / 25.5 ms | 205 us / 12.9 ms | 117 us / 7.36 ms | 14.6 us / 28.9 us |
| c city view | 155.3 | 1,254 | 491 | 193 | 263 us / 16.6 ms | 103 us / 6.5 ms | 41 us / 2.55 ms | 9.7 us / 22.1 us |
| d tech tree | 140.6 | 1,297 | 516 | 210 | 272 us / 17.1 ms | 108 us / 6.8 ms | 44 us / 2.78 ms | 10.1 us / 22.6 us |
| e1 tooltips | 155.8 | 1,289 | 510 | 206 | 271 us / 17.0 ms | 107 us / 6.7 ms | 43 us / 2.72 ms | 10.0 us / 22.5 us |
| e2 diplo overview | 155.9 | 1,286 | 508 | 204 | 270 us / 17.0 ms | 107 us / 6.7 ms | 43 us / 2.70 ms | 10.0 us / 22.5 us |
| e3 econ overview | 155.2 | 1,286 | 508 | 204 | 270 us / 17.0 ms | 107 us / 6.7 ms | 43 us / 2.70 ms | 10.0 us / 22.5 us |

Worst 16.7 ms slot, naive (mode i):

| Scenario | slot median | p95 | p99 | max | p99 spin / event | max spin / event |
|---|---|---|---|---|---|---|
| a idle | 3,489 | 3,492 | 12,242 | 12,293 | 2.57 ms / 161.6 ms | 2.58 ms / 162.3 ms |
| b pan/zoom | 3,489 | 12,288 | 14,864 | 23,738 | 3.12 ms / 196.2 ms | 4.98 ms / 313.3 ms |

REPORT.md rounds this to "worst slot, naive (p99 12-15k calls, max 24k): 2.6-5.0 ms spin, 160-310 ms event". Against a
6.4 ms frame at ~155 fps, naive spin is 4-6% of the frame.

### Per AI turn

| Mode | f1 (350->351) | f2 (351->352) |
|---|---|---|
| (i) naive, both threads: calls | 4.8 M (main 3,330,191 + core 1,490,171) | 4.2 M (main 2,761,047 + core 1,392,003) |
| (i) naive, both threads: spin / event | 1.01 s / 63.6 s | 0.87 s / 54.8 s |
| (i) naive, core thread only: spin / event | 0.31 s / 19.7 s | 0.29 s / 18.4 s |
| (ii) UI thread synchronous (Lua reads + engine getters + nested reads) | 1,660,792 calls: 0.35 s / 21.9 s | 1,511,110 calls: 0.32 s / 19.9 s |
| (ii) core thread, mod Lua inside the server | 79,875 calls: 0.017 s / 1.05 s | 84,105 calls: 0.018 s / 1.11 s |
| (ii) core thread, hooks remote | 117,568 calls: 0.025 s / 1.55 s | 114,767 calls: 0.024 s / 1.51 s |
| (ii) fire-and-forget, batched | 25,175 notifications + 4,900 commands: < 1 ms | 36,775 notifications + 4,627 commands: < 1 ms |
| (ii) corrected 2026-11-10 (section 7.2): batched only if the handler makes no synchronous call back | flag-only notifications 15,602 batched (< 1 ms) + up to 9,573 synchronous (up to ~2-3 ms spin) | 27,586 batched + up to 9,189 synchronous |
| core thread busy (for scale) | 25.15 s | 26.81 s |

## 3. Why kernel events are ruled out

- Event round trip 13.2 us median vs 0.21 us spin: ~60x.
- Naive event IPC costs 17-25 ms per frame, i.e. **below 60 fps** on traffic that runs at ~155 fps in-process.
- Even with only reads synchronous (mode ii) events cost 6.7-12.9 ms per frame; with client-resolved handles (ii')
  still 2.7-7.4 ms per frame (REPORT.md headline: "2.7-13 ms per frame").
- A naive AI turn would add 55-64 s of event latency to 25-27 s of compute.
- Conclusion in every source: **spin, or hybrid spin-then-block, never plain events**. The hybrid only helps when calls
  are back-to-back; across a 200 us idle gap it degrades to one event wake (7.4 us median, 136-138 us p99), so the spin
  window length matters (open question below).

## 4. Batching

Measured: one spin flag over 1,000 requests costs 4 ns per call; over 100 requests 7 ns per call. Mode (iii), one
flush per frame, costs 10-15 us per frame even with events, **but only works with a client-side read cache**.

Fire-and-forget traffic is already batchable today: 25-37k void notifications per turn (`setDirty` ~24k) and ~5k
commands. REPORT.md and the study treat this as solved ("< 1 ms" per turn). **Correction 2026-11-10 (epic 1200,
section 7.2):** only the notifications and commands whose handler makes no synchronous call back across the
boundary can be batched. The flag-only `setDirty` and `SetSpecificCityInfoDirty` (15.6k / 27.6k per turn) qualify;
the other 9.2-9.6k notifications per turn may have to be synchronous until a measurement says which ones re-enter.
In time this costs little (~2-3 ms per turn spinning); it matters for the protocol. Previously: "25-37k
notifications ... solved, < 1 ms".

**Drain-interval idea (drain the notification buffer at 3-5x the frame interval):** this appears in the project brief
for this section; **it is not in any of the sources read** and has not been measured. Nothing in the sources says how
stale a batched notification may be before the UI shows wrong state; the closest data are the headless contract's net
loopback rules (`Response*` messages must be delivered after the current `Update` returns and before the next, with
measured delays of 0-2 ms for player options and 25-100 ms for minor-civ pledge/bully responses).

## 5. What the proxy can answer locally

As far as the sources go (REPORT.md bottlenecks, study section 5, REVIEW.md sections 2 and 5):

| Traffic | Local rule in the sources | Share it removes |
|---|---|---|
| Lock and thread plumbing (`IsGameCoreThread`, `Has`/`Get`/`ReleaseGameCoreLock`, `GetScriptSystem`) | Becomes server-local; never crosses | ~1.1 M per turn, 77% of core-thread crossings; the 317 lock calls per frame (= ~158 lock/unlock pairs, nearly all re-entries by the thread that holds the lock; ~2 first-level waits per frame in the slot poll; corrected 2026-11-10 by the librarian per D17, see `interfaces-and-traffic.md` sections 5 and 9.1) |
| Wrapper lifetime (`Destroy`, `QueryInterface`) | Handled by the proxy's own wrapper objects | 55% of inbound per-frame calls |
| Static handles (`GetGame`, `GetPreGame`, `GetPlayer`, `Map::GetPlot`, `Get*Info`) | ID-based handles resolved on the client (mode ii') | 24% of inbound calls; (ii') removes 80% of synchronous calls |
| Slot status (`slotStatus`, `IsHuman`, `GetGameTurn`, `HasTurnTimerExpired`, `IsPaused`) | Client-side mirror the server pushes when something changes | most of the ~830 slot-poll calls per frame |
| Lua object identity (37k Plot, 32k City, 11k Unit pushes per turn) | Handles become (type, id) pairs with client-side tables | push traffic |
| Notifications, commands, `Destroy` | Batched, fire-and-forget, **only where the handler makes no synchronous call back** (corrected 2026-11-10, section 7.2; previously all of them) | 15.6-27.6k flag-only notifications per turn certainly; up to 9.2-9.6k more need a measurement; ~5k commands likewise |
| GameEvents hooks (30-38k value-returning calls per turn) | Keep GameEvents Lua inside the server ("mod Lua inside the server" row) | 115-118k -> 80-84k synchronous core calls |
| UI Lua reads (1.1-1.2 M per AI turn) | "a read cache or a server-side Lua host for UI queries" - **undecided** | the dominant synchronous load |

What the sources explicitly leave open: "the proxy's caching rules (what is safe to answer locally, when to invalidate)
are the design work" (REVIEW.md section 5, item 5). REVIEW.md section 1 lists "the proxy's caching and batching design"
as not validated.

## 6. Open design questions

1. **UI-Lua read path.** Read cache in the client vs a server-side Lua host for UI queries. Up to 53k calls in one slot;
   `Unit.IsHasPromotion` alone 300-440k per turn. Invalidation rules unknown. *Still open (2026-11-10): not a transport
   question; belongs to I1-C.* *(2026-12-13, ticket 5572, fork #90: what one Lua call into the DLL costs in the product,
   the map script's place, the start window and the three candidate read paths with their sizes: section 8.)*
2. **Two channels, one lock.** The server must serve the UI-thread and core-thread channels with the EXE's lock semantics;
   `Update` on the core thread overlaps UI-thread calls. *Answered for the transport (2026-11-10, epic 1200): channels
   `ui`, `core`, `aux` never block each other and the transport implements no lock; the server emulates the lock and
   thread role per channel (`ipc/PROTOCOL.md` 2.2, 2.3). The emulation itself is I1-B's.*
3. **Re-entrancy.** Each side services incoming requests while waiting (CanHandleAction -> shiftKey 15k per turn;
   engine callbacks inside notifications ~60k per turn). Deadlock and stale-read risk. *Answered (2026-11-10, epic
   1200): strict per-channel turn order; a side waiting for its RETURN services nested CALLs to depth 64
   (`ipc/PROTOCOL.md` 3.1); tested to depth 64 in both directions and cross-process (section 7). Constraint: a post
   handler may not call (section 7.2).*
4. **Spin budget.** Spinning burns one core per side per channel. How long to spin before blocking (hybrid uses 2000 x
   `_mm_pause`) and what happens across AI leader screens (20-89 s of near-zero traffic) are unmeasured. *Mechanism
   answered (2026-11-10): spin for `replySpinUs` / `idleSpinUs`, then block on a wake event plus the peer process
   (`ipc/PROTOCOL.md` 6); the budgets are set from task 1205's sweep (section 7.4).*
5. **Protocol overhead.** The microbenchmark is a single request slot returning an integer; "a real protocol adds
   marshalling, queueing and two threads' worth of contention" (study caveat). C++ objects (`std::string`,
   `std::vector`, `CvString`, FireWorks types) cross the interfaces today with VC9 32-bit layout (headless
   `why-32-bit.md`), so they must be marshalled, not shared. *Answered (2026-11-10): marshalling in
   `ipc/PROTOCOL.md` 5; the proxy side builds on the VC9 toolchain and the core uses no STL (7.3); per-call and
   per-post costs measured (7.4).*
6. **Save/load handshake.** The EXE hands the DLL its own stream objects; the server would serialize into a buffer the
   client copies into the EXE's stream. New, untested. *Transport part answered (2026-11-10): payloads above the
   data area are chunked; a 50 MiB call runs at 0.7-0.9 GiB/s in one process (`ipc/PROTOCOL.md` 3.4). The stream
   adaptation is I1-C's.*
7. **Database agreement.** The server opens its own DB copy; the UI's GameInfo stays in the EXE; the two must agree.
8. **Server restart.** Demonstrated for the shared texture (Gate 3), not for game state (REVIEW.md section 4).
   *Transport part answered (2026-11-10): restart, client and server crash, refusal and hang scenarios pass for
   x64 and x86 servers (section 7.5, `ipc/PROTOCOL.md` 7). Reloading game state through the resync hook is I1-B's.*
9. **Drain interval** for batched notifications (see section 4): unmeasured. *Mechanism answered (2026-11-10):
   posts are published at the next call, flush, wait, 1/8-full ring or after `flushIntervalUs`
   (`ipc/PROTOCOL.md` 4); the interval is set from task 1205 (section 7.4).*

## 7. The transport library (epic 1200, `ipc/` in this repo)

Status 2026-11-10: protocol draft 1.0 written (`ipc/PROTOCOL.md`), implementation in progress (tasks 1201-1205).
Measured results replace the provisional numbers here when task 1205 has run.

### 7.1 Design as drafted (2026-11-10, coordinator) [I]

- One section `Local\VPIpc.<clientPid>.<tag>`, created and owned by the client (the proxy inside the EXE); per-PID
  names keep parallel test instances apart. Layout in `ipc/include/vpipc/layout.h`, fixed-width fields only,
  layout hash 0x244ED16D identical in x86 and x64 [C] (pinned in `ipc/tests/test_layout.cpp`).
- Channels `ui`, `core` (one EXE thread each) and `aux` (any other client thread, serialised per top-level call: the
  render workers' ~214 calls per 30 s). Each channel: two 64-byte message lines, one data area shared by both
  directions under a strict ping-pong turn rule (a side waiting for its RETURN services nested CALLs, which is how
  the re-entrant callbacks of `interfaces-and-traffic.md` section 7 are carried), chunked transfer above the data
  area (save streams), and two single-producer rings for posts.
- Waiting: spin for a budget, then the microbenchmark's Dekker sleeping flag, then
  `WaitForMultipleObjects({wake event, peer process})`, so a dead peer ends every wait within one tick.
- The transport does not implement the game-core lock; the server (I1-B) emulates the lock and the thread role per
  channel.

### 7.2 Constraint for the proxy generator (I1-C): what can be batched (2026-11-10)

**Rule [C] (from the protocol design):** posts are drained by the receiver before any synchronous message on the
same channel, so a notification posted inside an engine-to-DLL call runs on the client's waiting thread before that
call returns, where the EXE would have run it. But **a post handler cannot make a synchronous call**: the peer is not
waiting on the channel, so the call could not be answered in turn order. The same holds in the other direction for
engine-to-DLL commands posted to the server: if the DLL code they run calls a `gDLL` getter, they must be calls.

**What the benchmark data supports** (`research/sources/boundary-benchmark/results.json`, keys `out_core` and
`in_core`, huge save turns 350-352; recounted 2026-11-10):

| Per AI turn (core thread) | f1 350->351 | f2 351->352 | Batchable? |
|---|---|---|---|
| All void notifications (`out_core` class `notify`) | 25,175 | 36,775 | |
| `setDirty` | 13,620 | 23,727 | yes [I]: sets a UI dirty flag, no read-back in the sources |
| `SetSpecificCityInfoDirty` | 1,982 | 3,859 | yes [I]: same kind |
| Everything else: `GameplayUnitShouldDimFlag` (2,972 / 2,923), `GameplayUnitTeleported` (1,652 / 1,576), `GameplayFOWChanged` (1,412 / 1,369), `netMessageDebugLog` (973 / 986), `GameplayUnitVisibility` (687 / 623), `GameplayYieldMightHaveChanged` (445 / 250), `GameplayUnitFortify`, `GameplayUnitWork`, `GameplayUnitSetDamage` (~130-210 each), smaller ones | 9,573 | 9,189 | **unknown: needs a measurement** |
| Engine -> DLL calls on the core thread other than `Update` (`in_core`; all of them are nested inside some outbound call, because the core thread's only depth-0 call is `Update` plus wrapper `Destroy`) | ~169k | 173,868 | they are synchronous calls already |
| of which `CvDllUnit::GetOwner` / `GetID`, `CvDllPlot::GetPlotIndex` | 12,362 / 12,296 / 6,995 | similar | |

The counters recorded calls per method and thread, **not which outbound call each inbound call was nested in**. So
REPORT.md's "the engine calling `GetOwner`/`GetID`/`GetPlotIndex` from inside notifications, about 60k per turn" is
not attributable per notification type from this data [I]. The headless traces (`engine-contract.md` 6.7) name one
case: `CvDllMap::UpdateDeferredFog()` inside `GameplayUnitTeleported`/`Visibility`/`Created`/`Embark`/`Destroyed`
and `GameplayCityCreated` (4,999 in a 100-turn A/A run), and `CvDllUnit::SetupGraphical()` inside
`GameplayEraChanged`.

**Consequence for the cost model:** at most 9.2-9.6k notifications per turn move from "batched" to "synchronous".
The nested inbound calls inside them were already counted as synchronous in section 2's (ii) rows. At the measured
spin round trip (0.21-0.3 us) that is about 2-3 ms per AI turn, against 0.35 s of synchronous UI-thread traffic, so
it is negligible in time. With events it would be ~0.1 s. The batched remainder is 15.6-27.6k per turn, still under
1 ms. The real effect is on correctness: classifying a re-entering notification as a post is a protocol error.

**Measurement needed (I1-C):** with the boundary-benchmark instrumentation, record for each inbound core-thread call
the outbound method it is nested in (a per-thread "current outbound method" set in the generated proxies), and run
one AI turn. That gives the batchable set exactly. Until then the proxy generator should make every notification
other than the flag-only ones synchronous.

### 7.3 Toolchains for the two sides (2026-11-10, decision D15) [C]

Measured with probes and the `ipc/` build on this machine (i9-13900KS, Windows 11 26100):

| Item | Value |
|---|---|
| clang-cl 19.1.7 `-m32` in the VS 2008 environment (`vsvars32.bat`), no `-std` flag: the DLL's own build mode (`build_vp_clang.py`) | `__cplusplus` 201103 (C++11), `_MSC_VER` 1500; relaxed (C++14) `constexpr` is rejected |
| same with `/std:c++14` | compiles; links only with `/Zc:sizedDealloc-`, because msvcr90 has no `operator delete(void*, unsigned int)` (lld-link: undefined symbol) |
| clang-cl `-m64` with the MSVC 14.43 STL (D15), CMake `CXX_STANDARD 14` | `__cplusplus` 201402, `_MSC_VER` 1943 |
| CMake 4.1.1 with clang-cl reporting `_MSC_VER` 1500 | adds `/INCREMENTAL:YES` to Debug links; lld-link rejects it ("could not open '/INCREMENTAL:YES'") |
| x86 executables against msvcr90 | need the `Microsoft.VC90.CRT` side-by-side manifest embedded; CMake embeds it with `mt.exe -outputresource`, which llvm-mt does not implement (the executable then fails to load); the SDK v6.0A `mt.exe` works |
| msvcr90 in WinSxS | `x86_microsoft.vc90.crt_..._9.0.30729.9635`; the VC9 headers request 9.0.21022.8 (redirected by publisher policy) |

Consequence: everything in `ipc/` is C++11 language, and the library core uses no C++ standard library type (the
VC9 library has no C++11 headers, and STL objects must never cross between the two CRTs). Rules:
`ipc/PROTOCOL.md` section 11. Build: `python ipc/build.py` (two clang-cl trees, `build/x86` VC9 and `build/x64` MSVC
14, both `/MD`).

### 7.4 Cross-process latency, spin budget and soak (tasks 1205 and 1209, 2026-11-10) [L]

Machine and build for every number here: i9-13900KS (32 logical CPUs), Windows 11 10.0.26100, power plan "Bitsum
Highest Performance"; clang-cl 19.1.7, Release, x86 client from the VC9 tree (msvcr90, C++11), servers from the x64
tree (MSVC 14.43 STL, C++14) and the x86 tree; library = team branch with tasks 1206 (post batching) and 1207 (attach
fix), binaries built from commit 88b694d / 573637b (soak); default WaitConfig unless stated. Raw data and summaries:
`ipc/results/bench-2026-11-10-0456.md`, `bench-posts-{pre,post}1206-*.md`, `spin-budget-2026-11-10-0643.md`,
`soak-2026-11-10-0439.md`. The microbenchmark columns were re-run in the same session, interleaved with the library
series. **Load caveat:** other teams' builds and test runs kept the machine at 5-93% CPU (typically 25-60%) against
the runner's 15% limit; every such series is marked LOADED in the `-runs.csv` files. Civ V was not running during any
series (the runner checked before each). 0 failures in every series.

**Calls, cross-process, x86 client, before task 1209 (us; pass 1 / pass 2; superseded by the next table):**

| Case | vpipc median | micro median | vpipc p99 | micro p99 |
|---|---|---|---|---|
| Empty call, x64 server, unpinned | 0.436 / 0.421 | 0.209 / 0.227 | 0.585 / 0.634 | 0.311 / 0.339 |
| Empty call, x64 server, pinned to CPUs 2/4 (P-cores) | 0.440 / 0.356 | 0.204 / 0.183 | 0.634 / 0.488 | 0.286 / 0.245 |
| Empty call, x86 server, unpinned | 0.473 / 0.463 | 0.233 / 0.232 | 0.616 / 0.613 | 0.335 / 0.341 |
| 3 x i32 in, 1 out (unpinned / pinned, pass 2) | 0.464 / 0.388 | | 0.682 / 0.516 | |
| 64-byte string in (pass 2) | 0.478 / 0.473 | | 0.703 / 0.591 | |
| 1 KB string out (pass 2) | 0.542 / 0.578 | | 0.766 / 0.866 | |
| One nested callback (pass 2) | 0.822 / 0.736 | | 1.075 / 0.960 | |

Before task 1209 a library call cost about twice the microbenchmark's bare request slot (+0.15-0.25 us per round
trip). *Until 2026-11-10 09:40 this paragraph said the 0.2 us had not been profiled, guessed extra shared cache lines,
and called the latency criterion of the epic's definition of done not met; task 1209 measured and cut it, below.*

**Per-call overhead, attributed and cut (task 1209, worker 1205, 07:55-09:34)** [L]. Same machine; library 5a84a05,
merged into the team branch as 4af16c6; load 6-16% (the quietest series of the day). Timing method identical to the
microbenchmark's (lfence, rdtsc, lfence; TSC calibrated against QPC; timer overhead 0.02-0.04 us per sample) [C]; one
bench defect fixed on the way (the client compared the mode string inside the timed region). The microbenchmark was
rebuilt from its read-only source and run in every set. Raw data: `ipc/results/bench-1209-attrib-2026-11-10-*`.

Attribution: one feature removed at a time in an uncommitted experimental build; empty call, x64 server, median of 5
run medians, load 8-16%; same-session microbenchmark 0.203 / 0.211 us pinned (spin / hybrid):

| Removed | pinned us (delta) | unpinned us (delta) |
|---|---|---|
| nothing (library before 1209) | 0.398 | 0.391 |
| `SideCtlLine::activeDepth` written on every call, into the line that holds this side's sleeping flag, which the peer reads in every publish | 0.333 (-65 ns) | 0.288 (-103) |
| `ep_enter`/`ep_leave`: 2 TLS lookups and 2 locked operations per side | 0.344 (-54) | 0.340 (-51) |
| clock read before the spin | 0.379 (-19) | noise |
| clock reads in `serve`/`next_message` | 0.387 (-11) | noise |
| all four together | 0.288 (-110) | 0.292 (-99) |

The effects overlap: the activeDepth store misses, and the next locked operation waits for the line [C, code read].
Per round trip the library moves the same 2 shared message lines as the microbenchmark [C].

Changes made (cumulative, pinned, empty call): activeDepth written only when this side's deepest depth grows
(0.393-0.425 -> 0.345); fast admission on non-shared channels with no TLS and no locked operation, the monitor
calling `FlushProcessWriteBuffers()` before it reads the active counts (asymmetric Dekker, `ipc/PROTOCOL.md` 7.2)
(0.324); 32 pause-and-look steps before a wait's first clock read (0.300); no clock read in `serve()` without a
timeout (0.283-0.301); WaitConfig cached per channel and the publish and quick look inline (`ipc/src/wait_fast.h`)
(0.265); hot channel members `__forceinline` (0.250). No layout or protocol change; the layout hash is unchanged.

**Calls after task 1209** (`ipc/results/bench-2026-11-10-0919.md`, 09:19-09:29, x86 client; us, pass 1 / pass 2):

| Case | vpipc median | micro median | vpipc p99 | micro p99 | vpipc p99.9 | micro p99.9 |
|---|---|---|---|---|---|---|
| Empty call, x64 server, unpinned | 0.277 / 0.217 | 0.209 / 0.227 | 0.372 / 0.361 | 0.311 / 0.339 | 0.480 / 0.417 | 0.443 / 0.456 |
| Empty call, x64 server, pinned 2/4 | 0.251 / 0.309 | 0.204 / 0.183 | 0.379 / 0.386 | 0.286 / 0.245 | 0.485 / 0.609 | 0.649 / 0.607 |
| Empty call, x86 server, unpinned | 0.206 / 0.213 | 0.233 / 0.232 | 0.344 / 0.344 | 0.335 / 0.341 | 0.436 / 0.521 | 0.502 / 0.505 |
| Empty call, x86 server, pinned 2/4 | 0.255 / 0.281 | 0.204 / 0.183 | 0.350 / 0.348 | 0.286 / 0.245 | 0.422 / 0.435 | 0.649 / 0.607 |
| 3 x i32 in, 1 out (unpinned / pinned) | 0.198-0.274 / 0.250 | | 0.33-0.41 / 0.35 | | | |
| 64-byte string in | 0.345-0.371 | | 0.47-0.49 | | | |
| 1 KB string out | 0.426-0.509 | | 0.51-0.57 | | | |
| One nested callback | 0.386-0.628 | | 0.65-0.77 | | | |

A 7-pass A/B at 09:15 (load 10-14%) gave 0.249 us pinned / 0.268 unpinned after 1209 against 0.410 / 0.388 before,
microbenchmark 0.203-0.210 / 0.198-0.212. **Verdict on the definition of done** ("latencies matching the
microbenchmark"): the empty call is now within 0.02-0.07 us of the microbenchmark's median in every configuration
(within 0.05 us pinned in the A/B; 6-20 ns outside that unpinned, where both are bimodal by P- or E-core), and the
tails match (p99.9 0.42-0.61 vs 0.44-0.65 us). The remaining ~40-60 ns per round trip: 19-35 ns are calls into and
between the library's .cpp files, which ThinLTO removes (measured 0.230-0.232 us pinned on an intermediate build;
not enabled, because a static library holding bitcode can only be linked by lld-link, and the consumers' linkers
are I1-C's choice); ~20 ns is the protocol's per-message work (the drain-before-message check of the incoming ring,
`ipc/PROTOCOL.md` 4 rule 1; callId, depth and turn checks; the RETURN copy from the per-depth slot; stats) [L, not
separated further]. Server bitness makes no difference. Against the section 2 projection: per frame in mode (ii)
(491-975 synchronous calls) +0.02-0.07 ms over the microbenchmark; per AI turn the UI thread's 1.5-1.66 M synchronous
calls in mode (ii) cost ~0.37-0.42 s, against the projected 0.32-0.35 s (was ~0.65-0.75 s before 1209).

**Posts** (12-byte posts, N posts then one verifying call, per post = batch median / N, x64 server):

| | before 1206 | after 1206 | micro (batch under one flag) |
|---|---|---|---|
| 100 posts + 1 call | 0.145-0.165 us | 0.069 us | 0.007-0.008 us |
| 1000 posts + 1 call | 0.145-0.165 us | 0.058-0.059 us | 0.004 us |
| after 1209 (09:29, `bench-posts-post1209-2026-11-10-0929.md`): 100 / 1000 posts + 1 call | | 0.051-0.070 / 0.034-0.035 us | 0.007-0.008 / 0.004 us |

Unpinned results were bimodal in one pass (0.107 / 0.092 vs 0.068 / 0.058 us), P-core vs E-core as task 1206 saw in
process. The microbenchmark's 4 ns is not reached and is not the right target: it had no per-record framing,
marshalling or handler dispatch. At 25-37k posts per AI turn (section 7.2) the posts cost ~0.9-1.3 ms per turn after 1209 (~1.5-2.2 ms before).

**Large payloads** (chunked, PROTOCOL.md 3.4): 1 MB 5.7-7.5 GB/s; 50 MB 0.63-1.75 GB/s, ~6x slower per byte
(after 1209, at lower load: 1 MB 5.8-8.0 GB/s; 50 MB in 1.24-1.36, out 1.59-1.86 GB/s).
Probable cause [I]: the data-area spill buffers above 4 MiB are freed after each use (`kTrimBytes`), so every 50 MB
transfer first-touches two fresh 50 MB buffers. Not fixed; save-sized transfers (tens of MB, rare) are the only user.

**Spin budget** (7 x 7 replySpinUs x idleSpinUs pairs x 5 gaps, unpinned, one pass; plus a 60 s idle run and a
flush series). Defaults set from it (PROTOCOL.md 4 and 6, `vpipc.h`):
- `replySpinUs` **100** (was 200). Below 20 a call that finds the server asleep pays two event wakes (median 9-33 us
  at 1 ms gaps, 29-60 us at 10 ms gaps); from 50 to 1000 it pays one (8-10 us and 14-20 us) and the values do not
  differ; client cycles per call are equal because the client stops spinning when the reply comes. 100 covers the
  single wake's p99 (36-90 us under this load) and halves the spin before blocking on a slow handler.
- `idleSpinUs` **50** (kept). Calls 10 us apart need >= 20 (0.40-0.56 us instead of 7-17 us). Covering 100 us gaps
  would need 200 and costs ~204 us of server spin after every burst instead of ~55 us. The first call of each
  6.4 ms frame pays one wake.
- `flushIntervalUs` **1000** (kept). With dense posts the delivery delay is ~0.57 x flush at the median and ~1.05 x
  at p99; the consumer's busy time is 34% / 19% / 12% / 9.6% of a core at 100 / 250 / 500 / 1000 us, over a ~8.5%
  floor for handling the posts. Sparse posts were delayed up to 16 x their spacing by the 1206 code (bug 1208,
  fixed 2026-11-10, below).
- Fully idle for 60 s: server 46.9 ms CPU (0.078% of one core), client below the 15.6 ms timer resolution; the first
  call afterwards 34.6 us, the second 0.92 us.

**Soak, 15 minutes: PASS** (04:40:44-04:55:46, commit 573637b, x64 server, seed 12345, replySpinUs 200 as then
defaulted, machine 62% loaded at the start). ui channel: 112.4 M calls including 223 bursts of 12-24k calls in one
16.7 ms slot, 2.25 M posts checked in order. core channel: 2,214 `Update` calls of 100-500 ms carrying 79.4 M nested
callbacks (19.9 M of them depth-2 calls back into the server) and 39.7 M server posts, each `Update` checking that
all its posts arrived before its RETURN. aux: one call a minute. Idle gaps of 34, 90 and 74 s. Zero failures, both
processes exited 0. Per active minute: ui p50 0.44-0.50 us, p99 0.90-1.08 us; core p50 0.38-0.43 us, p99
0.75-1.14 us; max 0.5-1.0 ms except 8-16 ms in five minutes (preemption under load). Private bytes flat (+88 KB
client, +32 KB server), handles constant (86 / 59). CPU: client 180-194% of a core while active (the ui thread
busy-waits through each frame by design), server 98-105%; in the idle minute 0.1% / 0.0%. First call after each
gap 21-36 us.

**Soak on the final code, 15 minutes: PASS** (09:39:52-09:54:52, team branch 4af16c6 with tasks 1208 and 1209,
default WaitConfig incl. replySpinUs 100, x64 server, seed 12345, load 10.5% at the start, Civ V not running;
`ipc/results/soak-2026-11-10-0939.md`) [L]. ui: 112.8 M calls including 205 bursts of 12-24k calls, 2.26 M posts
checked in order. core: 2,215 `Update` calls carrying 79.5 M nested callbacks (19.9 M depth-2 calls back into the
server) and 39.7 M server posts. Idle gaps of 34, 90 and 74 s. Zero failures, both processes exited 0. Per active
minute: ui p50 0.33-0.35 us, p99 0.66-0.72 us; core p50 0.34-0.35 us, p99 0.60-0.81 us (first soak: 0.44-0.50 /
0.90-1.08 and 0.38-0.43 / 0.75-1.14); max 0.1-0.6 ms except 2-12 ms in two minutes. Private bytes flat (+88 KB
client, +32 KB server), handles constant (93 / 66). CPU as in the first soak (client 194%, server 102% of a core
while active; 0.1% idle). First call after each gap 21-33 us.

**maxDepth through real endpoints** [L]: depth 64 succeeds; 65 is refused by the sender-side check and surfaces as
RemoteError, the next call is Ok. Receiver side (client limit 64, server 63): the server refuses a CALL at depth 64,
the error unwinds as RemoteError, the next call is Ok, the server exits 0.

**Library defects task 1205 found:** (1) the first call after attach could be lost (independently of 1204's B1, 4 of
30 runs; after the 1202/1207 fixes 100 of 100 attach-then-call runs succeed without any workaround); (2) bug 1208,
sparse posts delayed up to 16 x their spacing: posts every 100 us had 0.5-0.8 ms median / 1.5 ms p99 delivery delay
at any flushIntervalUs from 100 to 1000; posts every 1 ms with flush 1000 had 7.1 ms median, 15.1 ms max. Cause
[C]: `push_post` read the clock only at the 1st and every 16th unpublished record. Fixed 2026-11-10 (bug 1208,
worker 1203): the clock is read at every post while fewer than 16 records are unpublished. Same repro after the fix
(x86 client, x86 server, posts every 1 ms, flush 1000): p50 16-18 us, p99 1035 us, max ~1.1 ms (was 7064 / 15070 /
15070 us); posts every 100 us: p50 517 us, p99 1035 us. Batch of 1000 posts + call unchanged (58-98 us per batch,
P-core vs E-core spread). Bound, while posts keep coming: ~flushIntervalUs + one spacing for sparse posts,
2 x flushIntervalUs worst case (comment above `ChannelImpl::begin_post`) [L, light load with other teams' tests].

### 7.5 Robustness (2026-11-10 04:16:39-04:17:22, task 1204's harness) [L]

x86 test client (VC9 build) against the x64 and the x86 test server, Release, team branch at 3eab756 plus
uncommitted documentation (library code identical to 40d52b1); i9-13900KS, Windows 11 26100; Civ V was running on
the machine (not started by the team). Full report and logs: `ipc/results/robustness-2026-11-10-final.md`. Every
scenario passed on both servers, no run hung, no process was left behind.

| Case | x64 server | x86 server |
|---|---|---|
| Server crash inside a handler: client call returns `PeerDied` | 3.1 ms | 2.5 ms |
| Next call after the crash returns `Disconnected` | 0.005 ms | 0.002 ms |
| Client crash: server exits | 1.9-4.1 ms | 3.6-6.1 ms |
| Orderly close: server exits | 2.6 ms | 3.0 ms |
| Restart: first call after a new server, resync hook once, 10,000 verified calls | 114 ms | 113 ms |
| 21 restarts, kill to verified calls: median / max | 125 / 249 ms | 123 / 222 ms |
| Version / layout / schema refusal, both sides, readable text: server exits | 62-79 ms | 92-211 ms |
| Hung (hungAfterMs 1000, tick 100): `Hung` event / `PeerHung` returned | 1206-1220 / 1317 ms | 1312-1321 / 1433 ms |
| No client: server times out (2000 ms) | 2304 ms | 2227 ms |
| Attach race s0: call the moment `wait_for_server` returns, 40 attempts | 0 lost, slowest 16.9 ms | 0 lost, slowest 16.4 ms |

Found and fixed on the way: **bug B1**, where the first call after an attach could be lost for ever (1-10 of 40
attempts), because the server reset its cursors from the live sequence words after the client had already called.
It is fixed twice over: a two-phase accept, and cursors that reset to zero (`ipc/PROTOCOL.md` 7.2). **Bug B2**: a
lost resync-hook call broke the channel and the next call reported `ProtocolError` instead of the cause; a broken
channel now keeps its failure status. The hung-detection bound is `hungAfterMs + 3 ticks` for the event and
`+ 4 ticks` for a blocked call (decision D1 in the epic, `ipc/PROTOCOL.md` 7.3).

Re-run on the code with task 1209's fast admission (team branch 4af16c6, 2026-11-10 09:38:55-09:39:30, settle 0,
no other load found): every scenario passed again on both servers (`ipc/results/robustness-2026-11-10-post1209.md`)
[L].

## 8. One Lua call into the DLL in the product: cost, the start window, the read paths (ticket 5572, fork #90, 2026-12-13)

**The report (VoxPopuliTeam/VP64 #90, 2026-12-13, a trusted reporter; 0.1b8h1 for VP 5.5.1 on Linux with Proton 11.0
and LuaJIT as the game's Lua).** 200,000 calls a row after a first round: `plot:IsWater` 2.18 us against 0.06 in process,
`GetTerrainType` 2.18 / 0.07, `GetX` 2.45 / 0.06, `Map.GetPlot` 3.19 / 0.62, `Map.GetPlotByIndex` 2.75 / 0.41,
`Map.PlotDirection` 2.66 / 0.20, `plot:CalculateYield(0)` 0.13 / 0.16, CP's `Plot_GetPlotsInCircle` radius 3 106 / 15;
for about 18 s after a new game starts about 90 us a call (200,000 `Map.GetPlot` 18.1 s, moments later 0.64 s); a huge
Climatic map spends 60-92 % of its generation steps in these calls. Ticket text: `tracker/issues/5572-*.md`.

### 8.1 The call path, read in the code [C, main a99b46d2e and the 0.1b8 cut fa640f42e]

- **Where the Lua runs.** All interface, mod and map-script Lua runs in the EXE's 32-bit VM (proxy-design.md 11.5).
  Each DLL function there is a proxy thunk (`proxy_lua.cpp` `FuncThunk` -> `LuaCallImpl` -> `SendLuaCall`): it encodes
  the arguments with the Lua value codec (an instance as its token's type and server pointer) and sends `kRt_LuaCall`
  on the calling EXE thread's channel (`ui` for the main thread, `core` for the game-core thread); the server decodes
  the callee and arguments onto its scratch state of that channel, calls the DLL's function in protected mode and
  writes the results (`srv_remote_lua.cpp`); the proxy pushes them (`PushReplyBytes`).
- **Where the map script runs: in the EXE's VM, against the proxy.** The DLL's `CvMapGenerator` gets a server scratch
  thread whose globals' `__index` fetches the engine thread's globals; the script's functions are engine stubs called
  through the EXE's `CallFunction` (`kRtE_LuaCall`), and every `Map`/`Plot` call the script makes comes back as a
  `kRt_LuaCall` (proxy-design.md 11.5). Live evidence: 9.8-10.2 M crossings per Huge Continental_Drift map, all on one
  EXE thread, phase `in_flight` (server-host.md 22-22.4) [L]. Only the headless direct mode runs a map script in the
  server's own VM.
- **What is answered in the proxy without a crossing.** (a) 5242's sweep: `Plot.CalculateYield` from a lean cache per
  plot while the Lua epoch holds, **only with `[Performance] PlotYieldsOneCrossing = 1`**; 0.1b8, 0.1b8h1 and main ship
  it 0 (the installed VP64Options.ini, 0.1b8's patch notes), so with the defaults `CalculateYield` crosses like any
  other call. (b) On main only (ticket 5488, after 0.1b8h1): `Map.GetGridSize`, `IsWrapX`, `IsWrapY`, `GetPlot`,
  `PlotDirection`, `PlotXYWithRangeCheck`, `GetPlotByIndex`, `Plot.GetX`, `GetY`, `GetIndex`, from a per-thread cache
  while the map generation holds and no OTHER EXE thread has an engine call in flight (`proxy_mapanswer.h`). (c) The
  UI-Lua mirror of pure-listed functions is shadow-only in releases (`lua_mirror=0`): it answers nothing.
- **The reporter's build.** 0.1b8h1's crossing path is 0.1b8's cut fa640f42e: `git diff fa640f42e 12730802c` (0.1b8h1's
  5.5.1 cut) changes only 5469's bound on a call's result in `srv_remote_lua.cpp`. None of 5482 (a library table by
  reference), 5488 (the map answers), 5491 (about 0.5 us off each crossing) or 5501 is in it; all four are on main.
- **Expected per call, from the stamped profiles of server-host.md 22.4-22.8 (Windows, the map script's calls):** on
  0.1b8 a crossing about 3.3 us (proxy 1.07, transport 0.38, server around the DLL call 1.03, the DLL's pcall 0.71, less
  0.13 of stamps); on main about 2.8 us (0.82, 0.37, 0.78, 0.69) and 0.2-0.4 us for a map answer; the transport round
  trip alone 0.25-0.37 us (section 7.4). So about 2.3 us of each crossing is the patch's own bookkeeping and codec on the
  two sides, not the transport. A sparse call (more than about 50 us after the previous one, `idleSpinUs`) also pays
  one event wake of the server's service thread, 7-15 us (section 7.4): in 5491's stamped logs (PA2, Huge, 2026-12-11)
  the interface's calls during the InGame load cost 4-25 us each, almost all of it in `wait` [L,
  `server/evidence/5572/luaprof_series.py`].
- **The start window** (90 us a call in a dense loop) is not explained by anything in the code above: a dense loop
  keeps the service thread spinning. Measured in 8.3 (corrected 2026-12-15: it was open here, with three candidates; the
  live runs tie it to the server's post-load bake-ahead competing for CPU).

### 8.2 Per call, measured live (2026-12-15) [L]

Setup: workstation (32 logical CPUs), test copy c5h-551-b (EXE 26577625, VP 5.5.1 in the mods form), new games on VP's
Continental_Drift (a copy named CDrift5572), MapRandSeed/SyncRandSeed 5471, quick speed, Prince. Arms: **S** stock 32-bit
DLL; **P** the 0.1b8 installer as shipped (`VP64-Patch-0.1b8-for-VP5.5.1.exe`, the same crossing path as the reporter's
0.1b8h1, 8.1); **F** P with 5491's kept server and proxy swapped in (0.1b8 + 5482 + 5488 + 5491, the crossing on main);
**D** F with 5488's LUAPROF stamps (diagnostic build, never shipped); **Y** P with `[Performance] PlotYieldsOneCrossing = 1`.
A per-frame sampler (`server/evidence/5572/sampler_install.lua`, main thread, round robin, 8-30 ms of calls a frame)
ran for 160 s from the load screen, then the reporter's snippet (200,000 calls a row, two rounds) on the main thread and
on the Lua channel's thread. Steady values (sampler, 60-150 s after the first frame; us per call; n = 1 launch per arm):

| arm | Map.GetPlot | plot:IsWater | GetTerrainType | GetX | CalculateYield(0) | server's own us/call (proxy-lua-calls.tsv) |
|---|---|---|---|---|---|---|
| S Small | 0.36 | 0.11 | 0.11 | 0.11 | 0.13 | - |
| P Small | 3.23 | 2.38 | 2.52 | 2.61 | 2.75 | 0.92-0.96 |
| P Huge (140x88, 11 AIs) | 3.35 | 2.38 | 2.51 | 2.60 | 2.82 | 0.92-1.05 |
| S Huge | 0.39 | 0.11 | 0.11 | 0.11 | 0.17 | - |
| F Small | 1.58 | 1.59 | 1.64 | 0.17 | 1.75 | 0.45-0.62 |
| D Small (stamped) | 2.45 | 2.28 | 2.20 | 0.21 | 2.38 | 0.86-0.97 |
| Y Small | 3.05 | 2.34 | 2.45 | 2.55 | 0.23 | 0.90-0.96 |

- **0.1b8 reproduces the report**: the snippet's round 2 on the main thread under P Small gives `Map.GetPlot` 3.05,
  `IsWater` 2.33, `GetTerrainType` 2.16, `GetX` 2.21, `GetPlotByIndex` 2.61, `PlotDirection` 3.17 us (the reporter: 3.19,
  2.18, 2.18, 2.45, 2.75, 2.66), stock 0.08-0.34 us; the channel's thread gives the same within 0.3 us. CP's
  `Plot_GetPlotsInCircle` radius 3 costs 329 us under P against the reporter's 106 (their Lua is LuaJIT; stock's figure
  could not be taken: `include` of MapmakerUtilities failed in stock's context of the snippet).
- **The reporter's `CalculateYield` 0.13 us** is what `PlotYieldsOneCrossing = 1` gives (Y: 0.23-0.34 us, from the
  proxy's yield cache); with the shipped default 0 it crosses like any call (P: 2.5-2.8 us). So the reporter most likely
  runs with that key on [I].
- **Main's crossing (F) is about 0.8 us cheaper a call** (server side 0.93 -> 0.45 us, 5491) and answers `GetX`, `GetY`,
  `GetIndex`, `GetPlot`, `GetPlotByIndex` and `PlotDirection` from the proxy when cached (5488): `GetX` 0.17 us; `GetPlot`
  0.84-1.6 us (the sampler's running index misses the cache more than the snippet).
- **The map script's time** (Lua.log, first to last `Map Script:` line, n = 1): Small S 1.7 s, P 17.1, F 4.0, D 5.2, Y
  17.3; Huge S 6.8 s, P 63.5 s (54.9 s on 4 CPUs), D 18.6 s (stamped; no unstamped F launch on Huge). So a Huge map's
  script is about 9x stock on 0.1b8 and under 2.7x stock on main's path (server-host.md 22.7 measured 91 -> 16.5 s on
  Huge Continental_Drift with 12 civs, stock 7.3-9.8 s).
- **Split of one crossing** (D Small, main thread, in game, 10 s bins over 200 s, stable to 0.3 us;
  `server/evidence/5572/results/luaprof-D4.tsv`): 2.9 us in the proxy's stamps = proxy pre 0.21, encode 0.25, send 0.07,
  wait 1.48 (of which the server's own handling 1.17: decode in 0.19, callee 0.19, arguments 0.21, the DLL's pcall 0.38,
  results 0.06, encode out 0.14), receive 0.17, post 0.15. Transport and wake: wait less the server's handling = 0.31 us,
  the known round trip (7.4). **No lock wait shows**: no segment is left over beyond the transport's own 0.31 us. The
  stamps themselves cost about 0.6-0.7 us a call here (D against F in the table), more than the 0.13 us estimated in
  server-host.md 22.4, so the shares above are of a stamped call. Unstamped, about 1.6 of the 2.3 us an F crossing costs
  is the two sides' encode, decode and bookkeeping, 0.3 transport, about 0.3 the DLL's function in protected mode.

### 8.3 The start window: the server's post-load bake-ahead (2026-12-15) [L, mechanism under Proton I]

- **Not reproduced at full size on this workstation**: from the first frame on, every 5 s window of P Small, P Huge and D
  Huge stays within 15 % of the steady value (P Huge 0-5 s: `GetPlot` 3.45, `IsWater` 2.13 us); stock (S Small, S Huge)
  has no window either.
- **The server's post-load bake-ahead lasts the reporter's 18 s on Huge**: render.log's `post-load bake-ahead ... ended`
  comes 19.3 s (P Huge), 19.4 s (D Huge) and 20.7 s (P Huge on 4 CPUs) after the first drawn frame, against 5.2-5.6 s on
  Small (`server/evidence/5572/results/map-and-bake.tsv`). It bakes all 7475 land tiles of the whole map (radius -1, the
  default) with a prep worker busy about 15 s of it.
- **Under CPU contention the window appears**: with the EXE and the server held to 4 logical CPUs (process affinity of
  those two test processes, `server/evidence/5572/affinity5572.ps1`; P Huge, launch P9), per-call cost is +35-60 % for the
  first 10 s (`GetPlot` 4.15, `GetX` 3.81 us against 2.96 and 2.26 steady), +15-40 % from 10 to 20 s, and back to steady
  from 20 s, when the bake-ahead ends.
- **Why the reporter sees 30x, not 1.5x** [I, not measured: no Proton machine]: a dense loop stays fast only while the
  server's service thread keeps spinning (`replySpinUs` 100, `idleSpinUs` 50). When the bake-ahead's threads take the CPU,
  the service thread or the EXE thread is preempted, the spin runs out, and the call pays an event wake. On Windows a wake
  costs 7-15 us (7.4); under Wine without esync or fsync each wait and set goes through wineserver, typically tens of us
  each way, which fits 90 us a call. Questions for the reporter: the CPU's core count, and whether esync/fsync are on
  (`PROTON_NO_ESYNC`, `PROTON_NO_FSYNC`).

### 8.4 The three read paths of fork #90, sized (2026-12-15) [I, from 8.1-8.3]

| idea | what | size | risk | expected gain |
|---|---|---|---|---|
| a game-side read copy | the proxy answers pure plot-state getters (`IsWater`, terrain, feature, resource, owner, flags) from a per-plot table the server keeps current through a write-through hook in the DLL's plot setters | 4-6 days (fork change + proxy) | medium: a missed setter is a silent stale read; needs 5488's local verify over a map script, AI turns and a load | about 3.5 M of the ~6 M crossings left per Huge map: 5-8 s of a Huge map on main, at the crossing's price of 2026-12-15 (1.59-1.75 us) and this count; with #13759's Lua files, in our installer since 0.1b9, 0.6-0.75 s (6027, plot-state-table-design.md, the note at its top); interface plot reads too |
| map generation in the server's Lua | remote mode runs the map script in the server's direct-mode engine Lua host (server-host.md 2) instead of the EXE's VM (plan: server/evidence/5607/PLAN.md) | about 70 h | high: mods' VFS in remote mode, EXE-only globals, the same map for a seed (pairs() order 32 vs 64 bit), 5369's error text | every crossing of the map script: Huge from about 16.5 s (main, unstamped, server-host.md 22.7) to below stock's 6.8-7.3 s: the server's own Lua made one Huge map in 4.42 s `[L, n = 1, another machine and seed]`; about 4.5-6 s once 5790 and 5605 are in `[I]`; nothing for interface Lua |
| a cheaper call path | a lean wire form for an instance plus up to 3 scalars returning one scalar: fixed record, no value codec, no per-call callee decode, epoch bookkeeping only for impure functions | 3-5 days | medium: every Lua call's hot path; the 5242/0313 epoch rules must stay exact | a Huge map start with our installer's Lua files crosses about 2.1 M times, so about 0.9 s there `[I]` (6027); measured 2026-12-23 (8.7, slot A): a crossing 1.699 -> 1.275 us, 0.424 us less [0.395, 0.453] `[L]` (expected here: 2.3 -> 1.0-1.3); every interface and map-script call |
| the start window | the bake-ahead yields to Lua crossings (pause it while a crossing arrived within the last few ms, or cap its workers to cores - 2), and the reporter's core count and esync/fsync | 1-2 days | low | the 18 s window on Huge: the reporter's 18 s of 200,000 calls back to about 0.6 s |

Tools and raw results: `server/evidence/5572/` (drivers `drv5572.sh`, `seq5572.sh`; `summarize5572.py`,
`luaprof_series.py`; `results/summary.txt` with every arm's windows and snippet rounds). The 9 launches' full logs stayed in
`C:/c5-64bit-work/5572/live/inst-c5h-551-b` (not in git). *(Corrected 2026-12-17, 5623: that folder no longer exists;
only the committed `results/` remain, and its `proxy-lua-calls-*-top.tsv` keep the top 11 rows only.)*

### 8.5 schnetziomi5's scripting-interface preview: what it is, what it means for the split (ticket 5623, 2026-12-17)

Reading and design only: no build, no game run, no product change. Source: schnetziomi5's Community-Patch-DLL fork
(trusted, D358/D387), branch `lua_preview`, head **31602c2c8** (2026-12-16 02:03 UTC), the three newest commits
**0ca6cc993** "lua_tmp" (6 files), **85c98452a** "Run gamecore script functions through a scripting-neutral ScriptCall"
(39 files, +2,765 / -1,905) and **31602c2c8** "Run map scripts and World Builder Lua through IRemoteLuaState" (13 files,
+708 / -758), fetched by URL into a `--shared` clone of the local fork clone (`C:/c5-64bit-work/5623/fork`, handle
identity set, no commit, no push; `server/evidence/5623/s01_clone.sh`). The branch is **26 commits on upstream master
13e0e2ed9** (2026-12-08; #13776 included), 308 files against that base: the other 23 commits move the DLL off the
engine's libraries (FirePlace, database, localization, World Builder map, logs, files) behind an `IEngine` interface
(`GamecoreInterface/VpEngine.h`, `Interface/Legacy/LegacyBridge.cpp`). Its interface header calls itself "DRAFT
(prototype for performance measurements)". Marks: `[C]` read in that source or in this repository at main f078731d8,
`[I]` inferred.

#### 8.5.1 What the interface is `[C, GamecoreInterface/VpScripting.h at 31602c2c8]`

- **Values**: `ScriptValue`, 16 bytes (type, tag, 8-byte payload). Primitives inline: nil, boolean, integer (int64),
  number (double), **UID** (the 64-bit scripting UID of #13776; tag = its type tag) and "aux function" (output only).
  Opaque, owned by the host: string, **Other** (anything the DLL does not take: tables, functions, other userdata,
  threads; input only, can only be passed back unread), and the output-only **Record** (named fields), **Table** (rows of
  records whose columns are named once) and **List** (a sequence). Fields, cells and items are primitives, strings or
  passed-through values, never nested structures. The DLL never reads a script table.
- **A call**: `ScriptCall`, a virtual class with one data block (argument array, argument count, result array, its
  capacity, results pushed). Arguments are immutable and are the only values the DLL reads; results are everything it
  pushed, in order, never read back. The host implements the opaque operations (strings, conversions with the
  language's rules, records, tables, lists, extra result slots, `setError`).
- **Registration**: the DLL's export `getGamecore()` -> `IGamecore::getScriptApi()` -> `IScriptApi::registerApi(
  IScriptApiCollector*)`: utilities, gamecore utilities, gamecore types (name + type tag) and row arrays; per function a
  `ScriptFunction` pointer and an **info word**: `ReadOnly` (bit 0, changes no state) and `Batchable` (bit 1: returns
  nothing, fires no events, calls no scripts; "calls may be deferred and run back to back in their original order");
  0 = may write, not batchable. A call goes through `IScriptApi::execute(call, function, info)`, which catches every
  error (0 = success). **At 31602c2c8 every function is registered with info 0**: no function is marked `ReadOnly` or
  `Batchable` yet (`git grep` finds the bits used only in `ScriptingSupport.cpp`, to pass "writing" on to the executor,
  whose lock is a TODO).
- **UID** (`ScriptUID`): index bits 0-23 (1 or more; freed indices are reused first, so a host may keep its handles in
  one array indexed by it), type tag bits 24-31, serial bits 32-63 (new per object). The DLL checks every UID it gets.
- **Scripts the DLL drives itself** (`VpEngineScripting.h`, 31602c2c8): `IEngine::createRemoteLuaState(name)` gives an
  `IRemoteLuaState` with `runCommand(code)`, `runScript(file)`, `setGlobalFunction(name, ScriptFunction, info)`,
  `release()`. `CvMapGenerator` and `CvWorldBuilderMapLoader` no longer touch Lua: the map script is loaded by
  `runScript`, `GetMapInitData` and `GetGameInitialItemsOverrides` are run as command strings that pass their table's
  fields to receiver functions set with `setGlobalFunction` (`VpReceiveMapInitData`, `VpReceiveInitialItemsOverride`),
  `GenerateMap()` is a command; `GetMapPreview` / `GetMapPlayers` are typed C++ and the EXE-facing
  `CvDllWorldBuilderMapLoader` builds the setup screens' tables.

#### 8.5.2 How a call travels in the preview (32-bit, in process) `[C, Lua/CvLuaScriptCall.cpp, !CvLuaApiBase.*, ScriptingSupport.cpp]`

Every DLL function in a Lua state is the C closure `callTrampoline` with upvalues 1 = light userdata `IScriptApi*`,
2 = light userdata `ScriptFunction`, 3 = the info word as a number, and for an aux method 4 = the aux function's own
trampoline closure. A call reads the three upvalues, builds a `LuaScriptCall` on the C stack (16 argument and 16 result
slots of 16 bytes in place, node pools for strings and passed-through values), reads each Lua argument once (a whole
number in int32 range becomes Integer, a string points into Lua's buffer, an 8-byte userdata becomes a UID, anything else
Other = its stack index), calls `api->execute`, which wraps the function in `try`/`catch` (debug builds also log a
function whose return value differs from what it pushed), then copies the results out: records, tables and lists become
new Lua tables (a table's column names pushed once, shared by all rows), Other is the argument pushed again. An error
leaves the copy-out with the message on top and `lua_error` is raised after every C++ destructor has run. The ~3,480
API functions (CvLuaPlayer 1,277, CvLuaCity 617, CvLuaUnit 537, CvLuaGame 380, CvLuaPlot 278, ...) are unchanged
`lua_*` code compiled against a **stand-in layer**, `!CvLuaApiBase.h`: `lua_State` is `#define`d to `ScriptCall`, and
`lua_tonumber`, `luaL_checkint`, `lua_pushboolean`, ... are inline functions on the call's argument and result arrays
(no `lua_settop`, no table functions; errors throw).

#### 8.5.3 What it replaces, what still uses real Lua `[C]`

- **Replaced**: every registered API function (the `Method(...)` lists of the 13 `Lua/CvLua*.cpp` files, Fractal's 6,
  `CvLuaExe`'s 11, `CvLuaEnums`' integers) now runs on `ScriptCall`; registration goes through the collector, not
  `luaVp_pushcclosure`. About 80 call sites build results natively (`pushCreateRecord/Table/List`, `luaEx_value*`;
  CvLuaPlayer 46, CvLuaGame 17, CvLuaLeague 8, CvLuaUnit 6). Functions whose old results had other shapes are
  registered as `...Rows` (`Game.GetReplayMessage(s)Rows`, `GetAdvisorCounselRows`, `Player.GetReplayDataRows`,
  `GetImprovementOptionsRows`, `GetPotentialInternationalTradeRouteDestinations(From)Rows`,
  `GetEconomic/MilitaryStrategiesRows`) and functions that took tables under new names with plain arguments
  (`Fractal.CreateWithFlagBits`, `CreateRiftsWithFlagBits`, `BuildRidgesWithFlagBits`, `Player.SetPersonaTrait`,
  `SetEconomic/MilitaryStrategyIDs`, `GetCompetitiveSpawnUnitTypeForCombats` of Player and City). **The old names exist
  only as Lua adapters made by `GamecorePostProcess.lua`**: `Fractal.Create` included, which every map script calls.
- **Still real Lua (`lua.hpp`)**: the host itself (`CvLuaScriptCall.cpp`), registration and the support thread
  (`CvLuaSupport.cpp`: `LuaScriptingCollection`, `DoPostProcess`, `!VPDLL` with `GamecoreInit.lua`, `CallHook` and the
  other event calls through `ICvEngineScriptSystem1`, unchanged), contract D (`CvDllScriptSystemUtility.cpp`:
  `Push/Get*Instance` now `LuaSupport::PushInstance/ToInstance`, UID userdata), the EXE-facing World Builder loader
  (`CvDllWorldBuilderMapLoader.cpp`) and the legacy `IRemoteLuaState` (`Interface/Legacy/LegacyScripting.cpp`: a thread
  from `CreateLuaThread`; `runScript` = `LoadFile`, `runCommand` = `luaL_loadbuffer` + `CallFunction`, both inside
  `CallCFunction`; `setGlobalFunction` pushes a trampoline).

#### 8.5.4 GamecorePostProcess.lua's new order, and what it means for the proxy `[C path; I effect, not run]`

- **Before** (upstream master, our 0315 path, proxy-design.md 36): `GamecoreInit.lua` on the DLL's `!VPDLL` thread ran
  `do_gamecore_post` on the `gc_post` event; the server keeps that engine call and the proxy makes it per engine
  registration (`MakePostCalls`), so the post-process runs in the EXE's context.
- **Now** (85c98452a): `GamecoreInit.lua` no longer handles `gc_post`. The DLL's `RegisterScriptLibraries(L)` ->
  `DoRegisterScriptData(L)` registers the API into L's globals and then `DoPostProcess(L)`: `LoadFile(L,
  "GamecorePostProcess.lua")` on **the registration state itself**, then `do_gamecore_post(L's globals,
  REGISTRY.vpdllinternals, _LOADED.debug)`, which builds the adapters of 8.5.3, `Players[0..63]` / `Teams[0..63]` by
  `GetByID` (128 calls per registration) and the `Players` iterators, then clears the global.
- **Under our split as built**: the EXE's `RegisterScriptLibraries` is answered by the proxy, which has the server run
  the DLL's registration on a server scratch state (`kRt_LuaRegister`, proxy-design.md 11.5). The preview's
  `LoadFile(L)` then names a state that is no DLL thread: the server's `LoadFile` answers `UnknownThread` and false
  (`srv_remote_lua.cpp` `LoadFile`, main f078731d8), so `GamecorePostProcess.lua` never runs anywhere: no
  `Fractal.Create` (**every map script fails**), no `Players`/`Teams` tables, no `SetPersona`, `GetReplayData`,
  `GetImprovementOptions`, ... in any engine context. Even if the server ran it on its scratch state, the adapters would
  be server Lua closures (server values of one channel). **The fix belongs in the proxy**: after it has rebuilt the
  registered globals in an engine state, it runs `GamecorePostProcess.lua` there itself (the engine's `LoadFile` on that
  state, then `do_gamecore_post` with that state's globals, its mirrored `vpdllinternals` and `_LOADED.debug`), and the
  server ignores the DLL's `LoadFile` of the registration state (counted, not LOUD). The adapters are then engine Lua
  around proxy thunks, as on 32-bit. This replaces 0315's `gc_post` keeping for this form.

#### 8.5.5 The preview under the bridge as it stands (main f078731d8) `[C path; I effect]`

1. **Function shape not recognised.** `CFuncIdAt` knows master's wrapper W{f} (0313) and #13776's aux method
   W{f{W{aux}}} (5348). A preview function is `callTrampoline` with 3 or 4 upvalues, two of them light userdata:
   `WrappedFunc` (upvalue 1 must be a C function) and `AuxShape` (no upvalue 2) both refuse, so **every function crosses
   as a server value of the registering channel** (kLSRef): the 0313 failure class for all ~3,480 functions (a call from
   another EXE thread finds nil or "server value ... of channel N").
2. **Post-process not run** (8.5.4).
3. **UID instances**: the preview keeps #13776's 8-byte UID userdata and `vpdllinternals` metatables, which 5348 taught
   the bridge (upstream-13776-scripting-uids.md 10) [I: `luaVp_registerMetatable` / `luaVp_tryPushUIDObject` are still
   called the same way; 5348's `LearnMasterTypes` test not re-run on this form].
4. The map generator's `IRemoteLuaState` works on the existing scratch-thread path [I]: `CreateLuaThread` gives S linked
   to engine thread T; `runScript` forwards `LoadFile`; `runCommand` compiles the command on the server's S and runs it
   there, `GenerateMap`/`GetMapInitData` are fetched from T as engine stubs (`kRtE_LuaCall`, results as one table since
   5094), and the receivers set by `setGlobalFunction` live on S, so they run in the server without a crossing. That also
   ends 11.5's lost-result problem for `GetMapInitData` (its fields come back as receiver arguments). `collectgarbage`
   then runs on S, not in the map script's engine state (harmless [I]).
None of this affects today's product: the pin 1ce8dcba5 carries neither #13776 nor the preview.

#### 8.5.6 Design: how our split would carry the preview's calls `[I, design; nothing built]`

- **The wire form is the ScriptCall itself.** A Lua call becomes (function id, info, n arguments of 16 bytes, string
  bytes appended); the reply (n results of 16 bytes, string bytes, and per Record/Table/List a columnar block: field or
  column names once, then cells). The proxy plays `CvLuaScriptCall.cpp`'s host role in the EXE (read Lua arguments into
  slots; push results, building tables from the blocks); the server wraps the received slots as its own `ScriptCall`
  and calls `api->execute(call, function, info)`. **No Lua state, no closure push, no `lua_pcall` and no traceback
  handler on the server for a call** (8.2's server-side `callee`, `arguments`, most of `pcall`, `encode out`), and no
  general Lua value codec on either side (`kLUnsupported` disappears: the DLL never reads tables).
- **Registration** without running Lua on the server: the server calls the DLL's `getGamecore()->getScriptApi()->
  registerApi(collector)` with a collector of its own that records names, function pointers (-> ids), info words, aux
  functions, constants, type tags and row arrays, and sends that description; the proxy builds the engine tables and one
  thunk per id, then runs `GamecorePostProcess.lua` there (8.5.4). The closure-shape learning of 0313/5348 is not needed
  for this form. (The EXE still calls `RegisterScriptLibraries`; the proxy answers it as today.)
- **Instances are UIDs.** The UID crosses as its 8 bytes; it is valid on every channel and checked by the DLL, so the
  proxy needs no token table for it and 0576's stale-instance guard stays off (as 5348 already does for UID types). The
  documented index reuse lets the proxy keep its engine userdata in one array by index with the serial as the check,
  which bounds 10.5 item 4's ever-growing token table.
- **Other** (a table or function the script passes) stays in the EXE: the proxy sends a placeholder with the argument's
  index, and an Other result is that argument pushed again, exactly as the preview's host does.
- **The info word feeds the proxy's per-call policy.** `ReadOnly` is what the proxy's purity lists hold
  (proxy-design.md 16.9, `proxy/model/lua-pure-bindings.tsv`): once the DLL sets it, the epoch bookkeeping runs only
  for calls without it (5605's "epoch bookkeeping only for impure functions", read from the DLL instead of derived), and
  our audited lists become a check of the bits. Today every bit is 0, so nothing changes until he fills them.
- **Batching with order kept (`Batchable`).** Proxy side, per EXE thread: a batchable call is appended to a queue and
  returns at once; the queue is sent ahead of the next crossing of that thread, of ANY interface (not only Lua: an
  engine method into the DLL may observe the writes), inside the same message (one round trip for N + 1 calls); a
  crossing from another EXE thread first flushes every other thread's queue (the stock order: a write is done before
  its Lua call returns); and a cap (calls or bytes) flushes on its own. Open point: where a deferred call's error is
  raised (stock raises it at the call's own line; deferred, at the flush): either the bit also means "cannot fail on
  arguments it accepts" or the proxy checks arguments before queueing. **Gain for map generation is small**: of the
  10.25 M crossings of a Huge Continental_Drift map (server-host.md 22.4, 5488), 10.08 M are reads (dimensions 3.12 M,
  structure 1.65 M, plot state 3.54 M, `CalculateYield` 1.64 M, `Map.Rand` 0.13 M), so at most 0.17 M (1.7 %), about
  0.4 s a map at 2.3 us, are setters a batch could carry [I from those counts]. What cuts the reads is a local answer
  (5488, 5606) or fewer calls: with his Table/List results a bulk read (one call returning a whole map's plot types or a
  circle's plots as a table) is cheap to add, but only map scripts written to use it gain (a question for him, 8.5.8).
- **IRemoteLuaState** is the seam 5607 needs: a server that implements `createRemoteLuaState` with its own Lua host
  runs the whole map script in the server with no crossing and no DLL change. In the preview the `IEngine` is the DLL's
  own `LegacyBridge` (a static that calls `oneTimeInit(this)` at load, and `oneTimeInit` refuses a second engine), so a
  host cannot hand in its own yet (question 3 of 8.5.8).
- **Relation to 5605 (lean crossing): complements now, same saving later, no conflict if 5605 shapes its record as
  ScriptValues.** 5605 builds a fixed record for an instance plus up to 3 scalars returning one scalar against today's
  `lua_CFunction` form (server: push on a scratch state, protected call). With the preview the DLL's functions are
  `ScriptFunction(ScriptCall*)`, so 5605's server-side dispatch would be replaced, but its proxy-side record and wire
  message survive if each slot is (type, tag, 8-byte payload): the server then wraps the slots as a `ScriptCall`
  instead of pushing them on Lua, with no wire change. The two savings are the same bookkeeping, not additive; the
  preview's form extends it to every call shape (strings, records, tables, lists), not only scalar calls.
  **Relation to 5606** (proxy plot-state table): complements; the `ReadOnly` bit marks which getters a table may answer,
  the write-through hook stays ours. **Relation to 5607**: the preview provides its seam (above).

#### 8.5.7 Measurements: not taken `[I]`

- **Not buildable against our pin**: `git merge-tree` of 31602c2c8 into the x64 pin 1ce8dcba5 conflicts in **34 files**
  (Lua API files, `CvPlayer`, `CvPlot`, `CvUnit`, `CvSerialize`, FirePlace serialization, ...;
  `server/evidence/5623/mergetree-pin-vs-lua_preview.txt`), because the branch sits on upstream master past Release-5.5
  (#13776 and the AI changes since) plus the 23-commit engine-library migration our x64 build (closed-library stubs,
  `build_all.py`) does not carry. No server + proxy build of it exists, so the "across the boundary" leg cannot run.
- **The in-process leg** (his 32-bit DLL against its upstream base in the stock EXE with 5572's sampler) needs two 32-bit
  LTO builds and a mod set matching upstream master on a test copy: not run (desk held, D121 for the LTO link). Exact
  steps: `server/evidence/5623/s02_inprocess_plan.txt`.
- **Expected** [I, from 8.2's split of an unstamped crossing on main, 2.3 us = 1.6 bookkeeping + 0.3 transport + 0.3
  the DLL's function in protected mode]: a ScriptCall-form crossing about 1.0-1.3 us (transport 0.3, the proxy's slot
  reading and result building about 0.3, the server's slot wrap, id lookup and `execute` about 0.15, the function
  itself, the remaining budget and epoch bookkeeping), the same as 5605's target, on every call shape. On main's Huge map
  (about 6 M crossings left after 5488) that is the same 6-7 s 5605 expects, not on top of it. In process the trampoline
  adds a few hundredths of a microsecond per call (three upvalue reads, a 512-byte `ScriptCall`, a virtual call with a
  `try` block, the copy-out) to stock's 0.06-0.4 us.

#### 8.5.8 Questions for the author (for the MC to post on fork #90; the ticket holds the copy)

1. Will `ReadOnly` / `Batchable` be filled per function, and from what (a review, a tool)? Our audited pure list could
   seed `ReadOnly`.
2. `Batchable` and errors: may a batchable function fail on arguments it accepts? If yes, where should a deferred
   failure surface?
3. Will a host be able to give the DLL its own `IEngine` (or at least its own `createRemoteLuaState`) instead of the
   built-in legacy bridge, so that a 64-bit host can run map scripts in its own Lua?
4. `DoPostProcess` runs `GamecorePostProcess.lua` inside `RegisterScriptLibraries`, in the registered state. A host that
   registers the API somewhere else than the state it serves (ours) has to run it itself: is the file's contract
   (arguments: globals, `vpdllinternals`, `debug`) meant to stay stable for that?
5. Bulk reads for map scripts (a whole map's plot types, a circle's plots, as one Table or List): planned? They cut
   crossings more than any per-call saving.
6. The threading model for `execute` (the writing lock is a TODO): one lock for all, or per call kind?

#### 8.5.9 Not verified

- No line of the preview was compiled or run here; every effect under our bridge (8.5.4, 8.5.5) is from reading.
- The in-process cost and the boundary cost (8.5.7) are estimates.
- `CvDllWorldBuilderMapLoader`'s new table building under the proxy (setup screens, proxy-design.md 31) was not read
  against our boundary.

#### 8.5.10 The bridge learns the form: hutest's fake DLL, the failing-first checks, the design and its size (ticket 5699, 2026-12-17)

The form is schnetziomi5's (his Community-Patch-DLL fork, branch `lua_preview`, still at **31602c2c8** when fetched
2026-12-17 19:39 EST; trusted, D358; a draft not on upstream master). Our code is our own: nothing was posted outside,
nothing goes upstream (D344). Recipe: `server/evidence/5699/s01_clone.sh` (5623's --shared clone, the branch by URL,
the read files exported into `C:/c5-64bit-work/5699/preview`; no build, no push).

**What the fake DLL now plays** `[C; compiled and run 2026-12-18, below]`, only with
`build_hutest.py --scriptcall` (`HUTEST_SCRIPTCALL=1`; without it nothing changes):

- `proxy/tools/hutest/hutest_scriptcall.h`: the preview's `ScriptValue` (16 bytes), `ScriptCall` (40 bytes on x64,
  the same virtual order), `IScriptApiTable`/`Array`/`Collector`, `IScriptApi` and `IGamecore`, written from
  `VpScripting.h`/`VpGamecore.h` and ABI-compatible with them, so a host built against his header can call the fake.
- `hutest_dll.cpp` `RegisterScriptCall`: every function is `ScTrampoline` (his `callTrampoline`) with the upvalues
  light userdata `IScriptApi*`, light userdata function, the info word as a number and, for the aux method, the aux's
  own trampoline closure; a Lua-side `ScriptCall` (copy-in of each argument, copy-out of records, tables with columns
  named once, lists, Other as the argument pushed again, UIDs through 5348's cache); the collector writes into the
  registration state's globals as his `LuaScriptingCollection` does (types through 5348's `URegisterType`). The API:
  utility `HtSc` (`Answer`, `Fail`, `Throw`, `Echo`, `Text`, `Big` = 2^40, `List`, `CreateWithFlagBits`,
  `GetCounselRows`, the Batchable `Note` and `Noted`, constants `FLAG_A/B/C`, `Form`), type `ScPlayer` (tag 4, records
  5 and 6) with `GetID`, `GetByID` and the aux method `Cities` over 5348's two `UCity` records, array `HtScRows`; info
  words ReadOnly/Batchable set as a real filling would. `RegisterScriptLibraries` ends with his `DoPostProcess`: the
  ENGINE's `LoadFile("GamecorePostProcess.lua")` on the registration state, then `do_gamecore_post(globals,
  REGISTRY.vpdllinternals, _LOADED.debug)`. The export `getGamecore` gives the same API to a host that registers it
  itself.
- `hutest_host.cpp`: the fake engine gets a script system (only with the switch) whose `LoadFile` runs
  `kScPostProcess`, a stand-in for the mod's file after his contract (the `Create` adapter of `CreateWithFlagBits`,
  the `GetCounsel` adapter of `GetCounselRows`, `ScPlayers[0..3]` by `GetByID`, `__tostring` on the instances'
  metatable) and records the state it ran in. 21 checks: on the ui channel (`lua_sc_call`, `_error`, `_record_list`,
  `_rows`, `_other_identity`, `_uid`, `_aux_iterator`, `_array`, `_order`, then what only the post-process makes:
  `_post_ran`, `_post_flags`, `_post_rows`, `_post_players`, and `_post_engine_loadfile` = the engine's LoadFile ran in
  the registered engine state and not for the first, empty registration), and on the second thread bound to the aux
  channel with the ui channel's values (`lua_sc_xchan_call`, `_uid`, `_aux_iterator`, `_rows`, `_post`), each under its
  own `pcall`. `build_hutest.py` adds `lua_sc_named` (the functions named in `proxy-lua-names.tsv`) and
  `lua_sc_no_unknown_thread` (the report's unknown scratch threads 0), and the verdict `--scriptcall-expect gap`
  (exactly `SC_GAP_FAILS` fail, nothing else) or `pass`.

**Failing first, seen** `[L offline, 2026-12-18 17:45 EST, workstation; main c3c7c8c0f's bridge built at pin f3ecf56a4;
server/evidence/5699/gap-2026-12-18.txt]`: exactly the 13 checks fail that were predicted from the code on 2026-12-17
(`SC_GAP_FAILS`), the other 97 of 110 pass:

- The trampoline closures have light userdata upvalues, which `CFuncIdAt` (`WrappedFunc`, `AuxShape`) refuses, so every
  function crosses as a server value of the registering (ui) channel. On the ui channel calls, errors, records, rows,
  UIDs, the aux iterator, the array and the call order **pass**.
- On the aux channel four checks fail with the proxy's "server value ... of channel 0 used on channel 2 (nil)"
  (`lua_sc_xchan_call`, `_uid`, `_aux_iterator`, `_rows`).
- The functions have no names in `proxy-lua-names.tsv` (`lua_sc_named`).
- The server refuses the DLL's `LoadFile` on the registration state ("not a scratch thread of this service thread", LOUD,
  twice: `lua_sc_no_unknown_thread`), so `GamecorePostProcess.lua` runs nowhere: `lua_sc_post_ran`, `_post_flags`,
  `_post_rows`, `_post_players`, `_post_engine_loadfile`, `lua_sc_xchan_post`.
- `Echo(t) == t` is false because the bridge copies a table both ways (`lua_sc_other_identity`).

Without `--scriptcall` hutest is unchanged: 87 of 87, and `--break` passes (29 expected failures). Limit: these 13 checks
have never been seen green, because nothing carries the form yet; a fault in one of them would show when phase A turns
them green. Run: `server/evidence/5699/s02_gap.sh` (about 4 min, its steps side by side).

**Design of the bridge change, two phases** `[I, design; no product code until the MC and 5605's lead agree]`:

| phase | what | where | size | gain |
|---|---|---|---|---|
| A: the form works | (1) the server learns the trampoline: a C closure of 3 upvalues (light userdata, light userdata, number) or 4 (the same and a closure of the same C function with 3) whose C function lies in the DLL is a `kLCFunc` of (trampoline, api, function, info[, aux function, aux info]); `PushFunc` rebuilds it on any channel's scratch state (the light userdata are server pointers, valid on every channel); named like any function. (2) The DLL's `LoadFile` of a state that is the server's registration scratch state is recorded (file name), answered false, counted, not LOUD; the `kRt_LuaRegister` reply carries the file; the proxy, after rebuilding the globals in the engine state, calls the engine's `LoadFile(T, file)` and `do_gamecore_post(T's globals, T's REGISTRY.vpdllinternals or nil, T's _LOADED.debug)` and clears the global, as `DoPostProcess` does; skipped when the DLL did not call it (the first, empty registration). This replaces 0315's `gc_post` keeping for this form only | `srv_remote_lua.cpp` (CFuncIdAt, FuncDesc, PushFunc, LoadFile, the register reply), `proxy_lua.cpp` (the register handler), `vp_wire.h` (one reply field) | 1-1.5 days with tests; every `lua_sc_*` check but `lua_sc_other_identity` passes | map generation and every mod Lua work again under the preview (no `Fractal.Create`, no `Players` today); no speed change: a call still runs through the server's scratch Lua state |
| B: the ScriptCall wire | 8.5.6: the server calls `getGamecore()->getScriptApi()->registerApi(its collector)` and sends the description; the proxy builds the engine tables, the types (5348's `PushUidTypeTable`) and one thunk per function id with its info word; a call is (id, info, argc, 16-byte slots, string bytes, Other as the argument index) and its reply (slots, strings, per Record/Table/List a columnar block); the server wraps the slots as its own `ScriptCall` and runs `IScriptApi::execute`, with no Lua state; the proxy is the host of `CvLuaScriptCall.cpp` (copy-in, copy-out, Other pushed again from the caller's stack); UIDs cross as their 8 bytes; the info word drives the epoch bookkeeping (ReadOnly) | a new crossing beside `kRt_LuaCall` in `srv_remote_lua.cpp`/`proxy_lua.cpp`, `vp_wire.h`; contract D, events and the map script's `IRemoteLuaState` stay on today's path | 4-6 days with tests, **the same work as 5605's lean crossing** if 5605 shapes its record as ScriptValue slots (8.5.6): together about 5-7 days, not 3-5 + 4-6 | 2.3 -> about 1.0-1.3 us a call on every call shape (8.5.7), `lua_sc_other_identity` passes |

**Against 5605 as it is built** (2026-12-18, read in `proxy/include/vp_lualean.h` at 5605's local branch
`task-5605-lean-crossing` 99ee89b43, not pushed, not merged) `[C the two layouts; I the conclusion]`: 5605's lean record
already has the ScriptValue's layout, 16 bytes = u32 kind, u32 type tag, 8-byte payload, and its codes agree for nil (0),
number (3) and the object (4: there an instance's server pointer, here the UID). Only the booleans differ (there two kinds,
1 false and 2 true; here kind 1 with the payload 0 or 1, and 2 is the integer). Proxy and server always ship as one pair
and refuse another `kWireProtocol`, so changing these codes later costs no compatibility, and 5605 needs **no change now**:
phase B becomes an extension of `vp_lualean.h` (the kinds integer, UID, string, Other; the info word in the request's free
bits; the columnar reply blocks) with a `ScriptCall` over the received slots in `srv_lua_lean.h` beside `PushSlots`. With
5605 merged, what is left of phase B is about 2-4 days (the table's 5-7 together less 5605's own 3-5) `[I]`. This replaces
the request of 2026-12-17 that 5605 shape its slots first. (5605's own design text on that branch is also numbered 8.5;
8.5 on main is 5623's, so it takes the next free number when it merges.)

**The question the MC and 5605's lead have to answer before any product code**: is this order agreed: no product code
until a pin carries the interface; then phase A, alone; then phase B as an extension of 5605's merged record, with nothing
changed in 5605 now? Recommended: yes.

Phase A is needed the day a pin carries the preview (or its successor) and has no speed claim; phase B is the speed
and should be built once with 5605, not twice. Until the preview reaches upstream master or the MC names an x64 branch
carrying it, both stay design: the fake DLL and `--scriptcall-expect pass` are the acceptance test either phase must
turn green (phase A: all but `lua_sc_other_identity`; a phase-A run is `--scriptcall-expect gap` with
`SC_GAP_FAILS = {'lua_sc_other_identity'}`).

Not verified: no real build of the preview has run under the bridge (the fake is written from his header at 31602c2c8);
the sizes are estimates; no speed was measured.

### 8.6 The post-load bake-ahead gives way to Lua calls (ticket 5604 with 5831, 2026-12-20)

The follow-up of 8.3 (fork #90): after a load on a Huge map a Lua call into the DLL costs more until the server's bake-ahead
ends. Marks as above.

- **"Cap the workers at cores minus 2" does nothing** [C, main d1a9d9606]: the bake-ahead never had more than two threads: ONE
  prep worker (`pipeline.cpp` `prepRun`, normal priority) and the render thread (`THREAD_PRIORITY_ABOVE_NORMAL`,
  `srv_render_host.cpp`), which makes the idle bakes between two cameras and does not sleep after one. Two further
  threads matter, the two a call runs on: the EXE's and the server's service thread. 8.3's 4-CPU launch showed the probe
  without a crossing (`lua:control`) at twice its cost too, so the EXE's own thread loses its processor as well [L].
- **Processors 0-3 of the workstation are two P-cores with their siblings** (`cputime.py topology`) [L]: "4 CPUs" is two cores.
- **What is built: a pause** (`srv_bake_idle.h` `LuaDense`, on by default; TEST ONLY `C5_RENDER_BAKE_LUA_YIELD=0` switches it
  off; no server.cfg or options key). Inside the post-load period there is no background bake and no prep request while Lua
  calls come in densely: 4 a ms or more over a look of 1 ms or more, held 3 ms. The count is the one server-report.txt
  prints, read by the render thread through `srv_crossings.h`; nothing is added to a call. One bake per 250 ms still goes
  in, so the bake-ahead always ends. The tiles' order and bytes do not change, only when a background bake runs; a bake a
  frame waits for (predraw, held, near) is never held back.
- **It needs 5831's gap sample**, which is in the same build: without it the fit's estimate froze at 2.5, 7.3 or 42.5 ms by
  chance and alone decided the bake-ahead's length (90, 33 and 19 s;
  [terrain-bake-residency.md](../05-graphics-composition/terrain-bake-residency.md) 10.2).
- **The screening** [L, one or two launches an arm, so a direction and no statistics: workstation, c5h-551-a hidden, EXE and
  server on processors 0-3, Huge T350, 0.1b9h2 with the branch's server]. Extra cost of a call in %, the median of the 0.5-s
  bins against the same launch's own 35-75 s (geometric mean of five calls), by seconds after the first reading:

  | arm | launch | 0-5 | 5-10 | 10-15 | 15-20 | 20-25 | 25-30 | last tile |
  |---|---|---|---|---|---|---|---|---|
  | as main | ws6/01-0 | +511 | +61 | +35 | +24 | +1 | -3 | 19.2 s |
  | 5831 alone | ws7/01-a | +196 | +49 | +21 | +16 | -15 | -17 | 20.2 s |
  | 5831 alone | ws7/06-a | +461 | +35 | +34 | +4 | +1 | 0 | 17.7 s |
  | worker at a lower priority, 5831 | ws7/02-b | +259 | +51 | +29 | +20 | +2 | +1 | 18.2 s |
  | worker at a lower priority, 5831 | ws7/05-b | +239 | +53 | +39 | +42 | -1 | +3 | 21.1 s |
  | **pause, 5831 (as built)** | ws7/03-c | +137 | +17 | +8 | +10 | +8 | -2 | 26.6 s |
  | **pause, 5831 (as built)** | ws7/04-c | +118 | +17 | +9 | +10 | +7 | +4 | 26.3 s |
  | pause, lower priority, 5831 | ws8/01-d | +120 | +45 | +12 | +10 | +11 | +1 | 24.7 s |
  | pause, lower priority, 5831 | ws8/02-d | +131 | +9 | +9 | +7 | +9 | 0 | 25.8 s |
  | no bake-ahead | ws5/03-n (another copy, slow disk) | +2292 | +67 | +2 | -1 | 0 | +1 | - |

  It was not a quiet machine: a 4-job LTO link of another ticket ran from 11:24 to 12:48, beside all of ws6 and ws7 but its last
  launch; ws7/06-a and ws8 ran without it. The sampler itself calls without a pause between its probes, so the
  bake-ahead with it is longer than in play.
- **The laptop series** [L, 2026-12-20, laptop tb1-551 (4 cores with SMT, no E-cores), quiet timed jobs, Huge T350 (save
  C5522-HUGE_0350), 0.1b9h2 with the set of commit edbaa9a38 (mset.txt 0b2a6abf445b6989), uncapped, camera at rest; the rule
  `server/evidence/5604/rule5604.py` committed before the first launch; tables in `server/evidence/5604/tables/`]. Arms by
  test switches alone: S as main, G 5831 alone, Y both as delivered; P and Q as S and Y without the sampler. 6 launches an
  arm, the order turned, no launch left out.

  | point of the acceptance | measured (mean, 95 % interval) | the rule |
  |---|---|---|
  | 1: 4 processors (0-3, 2 cores with siblings), extra cost at 5-20 s halved | S +24.9 % [17.3, 32.5], G +29.1 % [27.5, 30.7], Y +12.1 % [9.8, 14.5]; Y - S/2 = -0.3 points [-4.3, +3.7] | NOT SHOWN (the estimate sits on the line) |
  | the same, how much lower | Y - S = -12.7 points [-20.7, -4.8]: lower for sure, by 51 % on average; G - S = +4.2 [-3.6, +12.0] | - |
  | 3: all processors, no script but the game's own, bake-ahead not longer | P 56.2 s [43.6, 68.7] (46.5 to 71.5), Q 56.7 s [56.1, 57.4]; Q - P = +1.1 % [-21, +23] of P | NOT SHOWN (main's own spread) |
  | the same with the sampler, 4 processors | S 30.5 s (24.2 to 55.5), G 25.3 s (24.6 to 26.1), Y 37.3 s (36.6 to 38.1) | - |
  | 2: all processors (8: 4 cores with siblings), the sampler running, no loss in the extra cost at 5-20 s | job 4 (ticket 5893, job 20261220-215516-5b70, launches 31-42): S +31.7 % [24.9, 38.4] (21.2 to 39.2), Y +17.8 % [14.8, 20.9] (14.5 to 21.8); Y - S = -13.8 points [-20.8, -6.8]: lower for sure, by 44 % on average | NO LOSS |
  | the same, the bake-ahead's length with the sampler, all processors | S 27.5 s [23.6, 31.4] (23.7 to 32.1), Y 42.4 s [41.0, 43.8] (40.3 to 43.9); Y - S = +14.9 s [+11.0, +18.9], +54 % of S [+40, +69] | - (no rule point; stated) |

  Why the numbers moved: with the pause, the render thread makes no background bake while the sampler's calls come in
  densely (2960-3610 idle calls paused and 624-665 slices ended per launch), so the EXE's thread and the server's service
  thread keep their processors, and the extra cost falls by half. The bakes so held back come later, so with a script
  calling, the last tile comes about 7 s later than main's mean (12 s later than main's median and than 5831 alone). Without
  a script, the game's own Lua (about 16,700 calls in the period) is dense in only 65-80 idle calls a launch, so Q hardly
  waits and its length is 5831's. Main's length spreads by chance (sd 12 s) because of the frozen estimate
  (terrain-bake-residency.md 10.2), which is also why point 3 cannot be decided with 6 launches. 5831 alone does not lower
  the cost [I: its estimate admits more bakes into the gaps than main's chance estimate did in most launches].

  Job 4 (ticket 5893, 2026-12-20 21:58-22:48 EST, the same set, save and rule; native helpers focus_guard.dll 10f1b22204672f52
  in place of jobs 1-3's 514894a0, compared inside the job only; 12 of 12 launches, none left out; tables
  `lap-all-sampler.tsv` and `rule-job4.txt`, notes `perf/evidence/5893/`): on all processors the pause also lowers the cost
  of a call while the sampler calls, with Y paused in 4605-4987 idle calls and 718-807 slices a launch (more than on 4
  processors, 2960-3610). The price is of the same kind as on 4 processors and larger: the last tile comes 14.9 s later than main's
  (42.4 s against 27.5 s). What job 4 does NOT show: the bake-ahead's length when no script calls; that is point 3 (P, Q
  above, NOT SHOWN). 5893's first acceptance text asked for that length; the hand-over and the rule's point 2 run S and Y with the
  sampler, and the MC corrected the ticket to the hand-over (MC-B #53828, 2026-12-20). Main's own length was steadier in job 4 (sd 3.7 s) than in
  jobs 1-3 (S on 4 processors 12.4 s, P 12.0 s) [L; why, not known].
- **A lower priority of the prep worker does not help** (the same table; built, reviewed and taken out again 2026-12-20): the
  render thread makes the bakes, the worker only prepares them. Who tries it again: a thread at a lower priority must be
  raised as soon as another waits for it (with 32 busy threads beside it 24 joins waited 1.0 to 12.2 s in all, 9.6 s at
  most; with the raise 0 ms; at the default priority 0 to 63 ms), and must not lower itself while it holds a lock [C,
  `c5r_bake_test` of commit 5c14e35b4].
- **The first 5 s are dear without a bake-ahead too, and that is probably the server's own start-up** [L for the times, I for the
  cause: no launch was made without the two]. When the first frame shows, the server still runs the units' pre-check (21-27 s
  on 4 processors, ends 3.2-6.4 s after it) and opens the model library (23-30 s, ends 5.6-9.8 s after it), and the EXE
  draws units and cities itself until each has gone over. Until then the game makes 3-17 frames a second; 80 % of the later
  38-47 comes back at 10.3-13.8 s, 0.8-4.7 s after the cities went over, in all 11 launches of ws6 to ws8
  (`server/evidence/5604/startup5604.py`). A pause of the bake-ahead cannot reach it: ticket 5882.

### 8.7 The lean crossing (epic 5605): design (2026-12-15, lead-5605; numbered 8.5 on its branch until 2026-12-21) [I until measured]

Status (2026-12-21): approved by the MC, written on branch `task-5605-lean`, tested offline; no live run yet, so the saving per call
is still an estimate. (Until 2026-12-21 this line said that nothing was built.)

**Worth, from counts (2026-12-21, lead-5605)** [C counts; I seconds: counts times the design's 0.5-0.7 us a call, a workstation
estimate]. 77-96 % of the calls that cross fit (runs of 2026-12-16 to 12-21, 5488's answers left out). Camera at rest or moving on
Huge: 400-700 calls a second, under 0.5 ms a second. Huge at T645-649 in our runs: 2,000-8,000 calls a second, 0.4-1.0 s a turn.
One player's session (T635-645, 4,271 s, a release build of 2026-12-15): 19,850 calls a second, 3.5-4.7 s a turn, of which 78 % of the
calls are two tutorial getters that run in every frame while the advisors are on; our instances have them off (9070), so our
runs never show it. Were the proxy to answer those two (`server/evidence/5605/ticket-draft-tutorial-getters.md`), about 0.7-1.0 s
a turn would be left for the lean form in that session: 18.6 M other calls, 4,350 a second, about 83 % of them fitting. AI turns with option 2: 0.05-0.07 s of 8-10 s.

**A raise inside a lean call** (5787's lock rule) [L-offline, 2026-12-21]: hutest `raise_lock_lua_core_3`, `raise_lock_lua_ui_2`,
`raise_lock_lua_ui_0`: a DLL Lua function raises a GameEvents hook while its thread holds 3, 2 or 0 game wrappers and the other
thread holds the Lua lock and asks for the game. `build_hutest.py --lean` sets the option; `lean_raise_used` says that all three calls went lean.
Pass with the option 1 and 0, and with 1 beside `--one-crossing`, 98 checks each (this branch's server, and its proxy without 5873's
change, which ends hutest before these checks: ticket 5913, `server/evidence/5605/hutest-5873.md`).
Failing first: the released 0.1b9h1 binaries (before 5787) fail `raise_lock_lua_core_3` and `raise_lock_lua_ui_2` by the time limit.

**The rule for going on** (fixed before the first live launch): `server/evidence/5605/rule5605.py`, a saving above 0.4 us a call with
its whole 95 % interval. TRAP [C]: the sampler's `plot:GetX` probe asks what the proxy answers itself since 5488
(GetX 0.26 us a call against 1.7 us for `plot:IsWater`, 5604's tables), so GetX shows no crossing; the rule reads
`plot:IsWater` and `plot:GetTerrainType`.
(Corrected 2026-12-23: this named `Map.GetPlot` too; slot A counted 5 M crossings of it a launch, 1.80 us each.)
A series the owner's game interrupts goes on at the next whole round, at most twice, within one boot and with the same sets
(agreed 2026-12-21 before any launch; the first START that day, 21:23, was stopped in its setup with 0 launches).

**Slot B1 `[L]`** (2026-12-23 06:27-07:57 EST, 0136 #56755 to #56843, c5h-551-b, set 9f62888ae6cf0b8b of 154490d15, pin 90095357a; other jobs beside it, no timing):
- Same map twice: four new Small games (lean 0, 1, 1, 0; seeds 5471): 3,312 plots each, 0 different, one SHA-256 (d4129325b6b3eb3e).
- `local_verify=1` with lean on, a new Huge game and its AI turns: 0 mismatches over 45 turns (the condition asks for 50; the last five were played in a second place, below). The step's own limit
  of 60 min ended it; a turn took 40 s at first and 95-144 s from turn 25 on. Sequence `verify2` goes on from the autosave of turn 45.
- What each part checked: map generation 248,338 engine-getter answers, 1,306,421 map answers, 1,852,633 lean calls; the 45 turns after it 84,893,733, 106,878 and 6,274,633.
  The proxy counts checked answers in total, not per script function.
- What the turns reach that a map generation does not: 197 of the 500 functions called (against the list of a Small game at turn 0), 193 of them lean. Of the 30 Lua names on
  the purity list 28 were called; five only by the turns: `City.GetMaxHitPoints` 4,480, `City.GetOwner` 5,220, `City.IsCapital` 8,886, `City.IsHasBuilding` 81,005,
  `Player.IsMinorCivDisplayedQuestForPlayer` 1,622,106 calls. Not called: `City.IsFranchised` and `Game.GetCorporationFounder` (corporations come late in a game; asked in the second place).
- The UI-Lua mirror checked nothing (0 answers): it is a shadow in the product and serves no answer.
server/evidence/5605/slotB1/.

**Slot B1, second place `[L]`** (2026-12-23 08:52-09:24 EST, 0136 #56956 to #57026, same instance, set and pin; other jobs beside it, no timing):
- The kept Huge game went on from turn 45 to 50, lean on, `local_verify=1`: 13,979,482 engine-getter answers, 60,974 map answers, 1,044,428 lean calls, 0 mismatches. With the first
  place: map generation and 50 turns, 0 mismatches, played in two launches with a save and load between them, not in one run.
- The two corporation functions, in our reference save Release-5.5-HUGE_0350 (87fbdfec..., turn 350, no turn played): 8 corporations, 3 with a founder, 117 cities.
  `Game.GetCorporationFounder` for each corporation and `City.IsFranchised` for each city and founder, twice, each call lean and again on the general way (nils added past the
  record's 4 arguments; the DLL does not read them): 16 and 702 pairs, 0 different; 29 of the 351 city and founder pairs franchised. 0 mismatches in the checked answers there
  (443,487 and 15,401). So all 30 Lua names of the purity list have been called with lean on. That a function changes nothing is checked only through the answers the proxy
  keeps, in total; the claim itself rests on the audit of the source `[C]`.
- The judge pushed before the run (2f721a050) said FAIL on the text's form: the Lua channel prints a returned text as a `%q` literal (quotes, a backslash before each inner line
  end). Mended after the run, conditions unchanged; both outputs are in corp.txt.

**D24 `[L]`** (2026-12-23 05:36-05:53 EST, 0136 #56644 to #56682, workstation, headless): `run_d10` tiny and standard PASS, parts 1 to 3, with this branch's
server (196dd2e918b1266f, 154490d15) and the lock's DLLs (x64 0aed11eaa6630b89, x86 00bf7f59c86ea120); the four direct plays' stats.db equal those of 5876's
kept run (36,853 rows tiny, 383,859 standard, both arms). It says that the server build plays the same game; the lean crossing itself is not in it, as no
EXE or proxy runs there. 15.4 min on four processors beside two other jobs; the run needs about 2.1 GB while it lasts and leaves 0.3 GB.

**Slot A, the live saving `[L]`** (2026-12-23 03:13-05:16 EST, workstation, c5h-551-b, 0.1b9h3 with the matching set of 154490d15 at pin
90095357a, Small map CDrift5572, seeds 5471, 6 rounds; `server/evidence/5605/slotA/`): the mean of `plot:IsWater` and
`plot:GetTerrainType` costs 1.699 us general (sd 0.023) and 1.275 us lean (sd 0.021): **saving 0.424 us, 95 % [0.395, 0.453]
(25 %). By the rule BETWEEN: 0.4 lies just inside.** 99.8 % of the calls of the lean arm were lean, 0 of the other; 0 crashes.
`plot:CalculateYield` (more arguments) saves 0.657 us [0.618, 0.697], `Map.GetPlot` 0.262 us [0.232, 0.291]. The Small map's script takes
1.94 s against 2.22 s (-0.28 s [-0.44, -0.13]). Stamped, one launch each (D0, D1), us a call: the proxy's own work around the wait
(pre, enc, send, post) 0.692 -> 0.297, the wait 1.189 -> 1.017, the whole call 2.084 -> 1.462; a call whose answer is an instance
(leanG) costs 2.459, of which 0.628 is the push of the instance. Round 4 was set aside before any figure was read (another
job's load, 04:03:33 to 04:14:13) and made again as part 2; with it in, in its replacement's place, or without the round whose
start met the same load, the verdict is BETWEEN too. The seconds of "worth" above were made with 0.5 to 0.7 us: at 0.424 us the player's session is about
3.0 s a turn, about 0.6 s once the two tutorial getters are answered, and a late Huge game about 0.3 to 0.6 s a turn `[I]`.

Baseline: main's crossing
(arm F of 8.2) costs 1.6-1.75 us a call in 5572's sampler unstamped (2.3-2.9 us stamped); the target is at most 1.3 us
for a call of the lean shape, the same sampler, unstamped.

**What the general crossing spends besides transport and the DLL** (read in the code at main 47fdceead) [C]. Proxy:
`LuaCallImpl`'s checks (map answers, sweep, mirror mode, `ArgsPureStubs`, which pushes the string `__instance` per
table argument), `PhaseWord` (epoch, in-flight and engine reads), `ProxyRt::Begin` (force-pure flag, thread state,
role, binding check, traffic and frame hooks, a staging frame, generation and plot-generation checks, `CallStart`,
QPC), the value codec (`EncTop` -> `Enc` per argument; an instance copies its type name out of `TokenStore` into a
`std::string`), `ProxyRt::End` (frame pop, epoch scope, blocked check, budget, map-answer engine-call scope, a copy of
the staged arguments into the channel), `Finish` (QPC, counters, a copy of the reply into the 64-slot return ring), a
second copy into `ReplyBuf`, then `PushReplyBytes` (a `Reader` and `Dec` per value). Server: `OnCall` (budget, an args
copy, `LockSync`, served scopes, the generation scope, `HandleRt`'s switch before `HandleLuaRt`), the callee
(`DecodeCallee`, cached by 5491), each argument through `DecodeValue` (an instance: its type name read into a
`std::string`, then `DecodeMaster` by name or `PushInstance`'s `LuaTypes` lookups), the 0576 stale check,
`LuaCallScope`, `LuaPCall`, `SrvLuaResult::Write` through the general encoder, `LuaStatAdd`.

**Which calls fit** (`server/evidence/5605/callmix5605.py` over `proxy/model/lua.json`'s argument and result kinds and
a run's `proxy-lua-calls.tsv`; output `server/evidence/5605/callmix.txt`) [I: the model's shapes are a textual parse;
the proxy checks each call's real arguments]. "Full" = arguments fit (at most 4 values, each an instance, integer, number
or boolean) and the result is no value or one nil, boolean or number; "args" = the arguments fit, the result does not
(an instance, a string, several values):

| run (calls counted) | full | args | neither | not in the model |
|---|---|---|---|---|
| 5471 P1, Huge, 5 maps and the start of each game, ui channel in flight (48.0 M) | 71.6 % | 26.1 % | 1.7 % | 0.6 % |
| the same without the 10 functions main's proxy answers itself (5488) | 95.8 % | 0.3 % | 2.8 % | 1.1 % |
| 5572 P2, Small, 160 s of play, interface only (11,430) | 88.5 % | 4.3 % | 4.9 % | 2.3 % |
| 2800 F1-T-off, tiny, interface play, older pin (27,533) | 86.3 % | 9.3 % | 3.9 % | 0.5 % |

The "args" share on Huge is almost all `Map.GetPlot` (a plot out), `Map.GetGridSize` (two numbers out) and
`Map.PlotDirection`, which main answers from the map cache when it hits. The misses are mostly a string argument
(`Map.Rand`'s log text, `Game.IsCustomModOption`) and tables. So about 9 in 10 crossings left on main fit fully.

**The wire form** (new method `kRt_LuaCallLean = 0xFFF00016`, `kWireProtocol` 3 -> 4 (2 -> 3 until 5668 took 3 on main); layout in a new header-only
`proxy/include/vp_lualean.h` shared by both sides and tested offline on its own). Request: u32 function id (a
`kLCFunc` id only; a server value, `kLSRef`, never goes lean), u32 word (bits 0-2 the argument count 0-4, bits 30-31
the phase as `kRt_LuaCall`'s), then one 16-byte slot per argument: u32 tag (nil, false, true, number, instance),
u32 type (an instance's index in a fixed list of type names in `vp_lualean.h`: Area, City, Deal, League, Player, Plot,
Team, TeamTech, TeamTechs, Unit, Game, Map; a token whose name is not listed makes the call general), u64 payload (the
number's f64 bits, or the instance's server pointer). Trailing nils are sent as slots, so the server's stack is what the
general crossing builds. Reply: u32 kind: 0 no result, 1 nil, 2 false, 3 true, 4 number (an f64 follows), 0x10 = the
general reply follows exactly as `kRt_LuaCall`'s RETURN (status, results or the error message). An error, a string, a
table, an instance or more than one result take 0x10; the proxy then copies the bytes into `ReplyBuf` and pushes them
with `PushReplyBytes` as today. So any call whose arguments fit may go lean whatever it returns.

**Proxy side.** In `LuaCallImpl`, after the map answers (5488) and the sweep (5242): the call goes lean when the option
is on, the callee is a `kLCFunc`, the UI-Lua mirror is not answering (mode 2, `lua_mirror=1`, keeps the general path for
pure-listed calls) and the thread's channel is decided (corrected 2026-12-15 by w1-5605's reading: was "traffic recording is
off"; the proxy has no traffic recording, only `counters=1`, on by default, and the lean call makes the same `g_traffic.Add`); then the arguments are checked and
written in one pass (`lua_type`, `lua_tonumber`; an instance table's `__instance` read with a registry-anchored key, a
master-form userdata through `MasterInstanceAt`; `TokenStore` gains a lean type byte per token, filled at `Append`, so
no name is copied). The encoder allocates nothing (no Lua string is created: no GC step, so no `__gc` can run while
the request is half written), so the slots are written straight into the channel's call writer, with no staging frame
and no second copy. A shape that does not fit falls back to the general path before anything is sent. The lean call
keeps every rule the general one has where the result could differ for a Lua call: the blocked-call check and the same
failure policy (`CallFailed`), the turn budget's out-call frame, the counters (a `kRt_LuaCallLean` row in
`vpproxy-calls.tsv`), the thread's call depth (served calls nested in the wait see the same depth as today), the
release queue flush; it skips what is constant for a Lua call (role, frame hooks, Init/Uninit and plot-generation
checks, the map answers' engine-call scope: `proxy_mapanswer.h IsLuaMethod` names the new method). A reply of kinds 0-4
is read in place from the channel's data area (pushing a number or a boolean cannot cross), so the return ring's copy
is skipped too.

**Server side.** `OnCall` tests the lean method before `HandleRt`; `LockSync`, the budget frame, the served and
generation scopes and the counters stay as they are. The handler: the callee from the 5491 cache, each slot pushed
directly (an instance by the type list's fixed `std::string` into the same `DecodeMaster` / `PushInstance` as today, so
both instance forms, 5.4.8's tables and 5.5.1's userdata and UIDs, behave as before; a per-state cache of the resolved
type is a second step only if the stamps show the argument decode still large), the 0576 stale check over the instance
slots (a stale instance answers nil, as today), `LuaCallScope`, `LuaPCall`, `FlushReleases`, then the lean reply when
the results fit, else `ret.u32(0x10)` and exactly the general result writer. `LuaStatAdd` counts the call under its
function and phase as before; `proxy-lua-calls.tsv` gains a last column `lean_calls` (tools read it by name).

**Purity and epochs.** A pure-listed function (purity.tsv's `lua` lines, `proxy/model/lua-pure-bindings.tsv` through
`derive_purity`) goes lean with no epoch work at all: no `CallStart`/`CallEnd`, so neither the epoch nor the in-flight
count moves, as mirror mode's `ForcePureNext` already does for these calls. Change against today's shadow mode: there a
pure-listed call still moves `g_epoch` (discounted only in the Lua epoch), so after 5605 the engine-getter mirror's
entries also survive pure Lua calls. That is exact if and only if the purity list is right, the assumption mirror mode
already rests on. Every other function is impure: `CallStart` before the send and `CallEnd` after the reply, as
today (epoch moved at both ends, counted in flight meanwhile). Nothing is answered from a cache by the lean path: it
only carries the call more cheaply.

**Switch.** `[Performance] LeanLuaCrossing` in VP64Options.ini (options/, the installer's schema), read once at the
boot like `PlotYieldsOneCrossing`: 1 lean, 0 every call general. One build gives both arms of the series; release
default to be set by the MC (proposal: 1).

**Measurement and checks.** (1) Offline: `vp_lualean.h` round trips against stock Lua 5.1.4 (32-bit proxy toolchain and
x64), every tag, trailing nils, every reply kind, the 0x10 fallback, a type outside the list; the proxy's and the
server's existing Lua tests (`luacrossing`, `libref`, `mapanswer`, `luamultret`, `wire_protocol`, `test_purity_drops.py`,
`purity_unit`). (2) Speed [L, grade A]: one unstamped build of the branch on the workstation's c5h-551-b (VP 5.5.1 mods
form, CDrift5572, seeds 5471, Small), 5572's sampler (`server/evidence/5572/sampler_install.lua`), LeanLuaCrossing 0
and 1 interleaved, at least 6 launches each, quiet lock held, steady window 60-150 s: per function mean, sd and 95 %
interval and the difference with its interval; one main build launch as a sanity check that arm 0 equals main. (3) Why:
the 5491 stamp injector extended to the lean path (`server/evidence/5605/inject5605.py`, a diagnostic copy never
shipped), one launch per arm: the split of 8.2 with the proxy pre, encode, receive, post and the server decode and
encode-out segments shrunk. (4) Identity: runbook 3.5e (the same map twice, plot by plot) with the option 0 against 1;
D24 tiny and standard (`run_d10`; the DLL is unchanged, so this checks only that the server build is); a
`local_verify=1` launch with the option on: zero mismatches over the counted answers (the engine-getter mirror and the
map answers under the new pure-call rule). (5) One VP 5.4.8 build launch (tables form) with the option on: map
generation and 60 s of sampler, lean and general counts per function, no LOUD line. (6) The Huge map script's time,
option 0 against 1, 3 launches each, for fork #90's reply.

**As built (2026-12-15, branch task-5605-lean-crossing; offline tests only, nothing live yet)** [C, read and tested by
w1-5605 and w2-5605]:
- Proxy (`proxy/src/proxy_lualean.h` the encoder, `proxy_lua.cpp` the branch in `LuaCallImpl`, `proxy_rt.cpp`
  `ProxyRtInt::LeanChannel` / `LuaCallLean`, counter row `rt:LuaCallLean`): `TokenStore` entries carry a lean type byte
  (`vpll::TypeIndex`) published with the entry; `LookupLean` reads it without a lock and without copying the name. The
  `__instance` key is a string kept in the registry (stored once per global state). Refusals are counted by reason (too
  many arguments, string, table, userdata, other type, unknown token, unlisted type, pointer 0) in the shutdown line
  `local: lean crossing ...`. `LeanChannel` gives none (the general path) for no endpoint, an undecided thread or a
  thread at the staging depth limit. The thread's depth is left alone: the general `End` pops its frame before sending,
  so a call served in the wait sees the same depth. Pure-listed lean calls skip the UI-Lua mirror's would-hit counting
  in shadow mode with `local_verify=1` too, so that run checks the no-epoch rule. A map-answer miss (5488) goes lean;
  the cache is filled from the `kRpGeneral` bytes, or for a scalar from bytes built as the server's `EncodeValue` writes
  them (`ScalarAsGeneral`, checked offline against `PushReplyBytes`). The budget files the lean call under the Lua class
  on both sides (`vp_budget.h ClassOfRuntime`, added by the lead; `kRt_LuaSweep` is still filed as other).
- Server (`server/src/remote/srv_lua_lean.h` `PushSlots` and `CallAndReply`, `HandleLuaCallLean`, `OnCall` before
  `HandleRt`): **`kRt_LuaCall` now goes through the same `CallAndReply`**, so the general reply and the lean general body
  are one code. `proxy-lua-calls.tsv` has a last column `lean_calls`; `server-report.txt` a separate line
  `Lua: N kRt_LuaCallLean` (so `run_proxy_game.py`'s parse of the Lua line is unchanged); a lean call's errors are still
  counted under the site text `kRt_LuaCall`. The dll-fatal report describes a lean call's slots.
- Offline proof: proxy `proxy/tests/lualean` 65 checks (record, refusals, encoder against Lua 5.1.4 values slot by slot
  against a model of the general codec, 0 Lua and 0 C++ allocations over 20,000 calls) in clang -m32, -m64 and MSVC x86
  ASan; server `server/tests/remote/lualean` 42 checks incl. 156 general/lean pairs (13 fake DLL functions x 12 argument
  sets: the same Lua-visible arguments, the lean reply the scalar of the general RETURN or `kRpGeneral` + that RETURN
  byte for byte), stale, error and 5469 refusal paths, 0 allocations, ASan; 5 mutants of `srv_lua_lean.h` all caught.
  A proxy of the new protocol meeting a server of the one before is refused in 0.3-0.5 s with exit 3 and the report route
  (`proxy/tools/test_proxy_rt.py --only-wire`, case wire-prev-server). Not covered offline: the product's
  `MasterInstanceAt`, `DecodeMaster`/`PushInstance` with real DLL types, `StaleArgs`, `OnCall`'s dispatch: the live checks.
- Offline timing [L, indicative, not the acceptance]: the lean encoder for `plot:IsWater`'s shape 31-32 ns against
  54-60 ns for a model of `EncTop`; `CalculateYield(0, true)` 41-47 against 71-74 ns (clang-cl -m32 /O2, best of
  5 x 2,000,000; staging and copies left out of the model).
- Diagnostic stamps of both paths (never shipped): `python -I server/evidence/5605/inject5605.py <git-archive copy>`
  (28 exact anchors in proxy_lua.cpp, proxy_rt.cpp, srv_remote_lua.cpp, srv_lua_lean.h, srv_rt.cpp; exit 2 on a missing
  or doubled anchor with nothing written, 4 when already injected, 1 on a checkout), then the copy's own builds (proxy
  39 s, server `--no-proxy` 84 s, 2026-12-15 [L] for the build). Lines `LUAPROF5605 proxy|server path=general|lean|leanG`
  (leanG = a lean request whose reply was `kRpGeneral`); the lean path has an extra `args` segment (the encoder) inside
  `pre`; a refused lean encode re-takes p1 as general. Read with `server/evidence/5605/luaprof5605.py <run dir>` [`--bin S`].
- MSVC x86 turns a signalling NaN into a quiet one through the x87 stack on both paths; Lua makes only quiet NaNs.

**Expected** [I]: of the stamped 0.85 us on the proxy side and 0.79 us on the server side (8.2) about half goes; a lean
call about 0.9-1.2 us unstamped. Map scripts gain about that on each of their crossings: about 2.1 M a Huge map with our installer's Lua files (6027; was ~6 M, before #13759).

## Contradictions and uncertainty

- The study's prose says "roughly 0.25 s of IPC per AI turn"; its own projection table and REPORT.md give 0.32-0.35 s
  for the UI-thread synchronous part of mode (ii). The study's table also lists 0.35 s per turn for **both** (ii) and
  (ii'); REPORT.md gives no per-turn (ii') figure.
- Naive per-turn spin: REPORT.md "1.0 / 0.87 s", study "0.9 to 1.0 s", memory note "~1 s": same data, different rounding.
- Instrument overhead (30-50 ns per counted call) was estimated, not measured, and is inside every per-frame count.

Sources: `research/sources/boundary-benchmark/RESULTS.md`, `results_table.md`, `projection.txt`, `REPORT.md` sections 4-5
and Bottlenecks; `research/sources/thin-client-study.html` sections 3, 5, caveats; `research/sources/REVIEW.md` sections 1,
2, 4, 5; `~/Documents/civ5-headless/docs/engine-contract.md` section 6.4 and `docs/why-32-bit.md` (read in place).
