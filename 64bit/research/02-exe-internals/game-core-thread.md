# The game-core thread: what lets it call `ICvGame1::Update`, and the update hold

Issue 0335, 2026-11-15, implementer impl-B-0335 (account B), branch `task-0335-stall-dump-read`. Read from the three
dumps of issue 0317's AI-turn stall (`research/05-graphics-composition/unit-state-ii.md` 5 and 9) with cdb 10.0.26100
(Windows SDK, official) and from the EXE file of the test instance c5h-e (SHA-256 `04cfdc71...8814c3`,
TimeDateStamp 0x546CD0A8; its `.text` is byte-identical to the Steam EXE's, `addresses.md` conventions). No live game.
Marks: `[C]` read in the disassembly of the dump or of the file, `[L]` seen in a run's logs or counters, `[I]`
inferred. Addresses are VAs at ImageBase 0x400000. This file describes behaviour only; no disassembly or decompiler
output is committed (D83). The rule was recorded nowhere before (increment 3 sheet, item N12).

## 0. In short

1. **The game-core thread runs one `ICvGame1::Update` per request and then suspends itself** `[C]`. Its loop
   (thread procedure 0x82A360) checks a "suspend requested" byte under a critical section and, when it is set, calls
   `SuspendThread` on its own handle. The step it runs after each wake-up (0x4D8BF0) calls `Update` once, then sets
   the "suspend requested" byte again. So between two updates the thread sits in `SuspendThread`, which is where both
   stall dumps show it.
2. **The main thread wakes it** `[C]`. The main thread's frame function (around 0x7258E5) calls the update request
   0x53AF10 when its frame-time accumulator is due. In the threaded mode (the one in use: the thread object exists),
   the request returns at once while an update is still pending (counter `+0x40` > 0); otherwise it sets the pending
   counter to 1 and resumes the thread (0x82A320: clears the byte and calls `ResumeThread`). When the request finds
   no thread object yet it creates the object and starts the thread.
3. **The update hold** `[C]`. A global counter at **0x2DE044C** stops every `Update`: the thread's step (0x4D8BF0),
   the synchronous path of the request (0x53B021, used when threading is off or fewer than two worker threads are
   reported) and a third `Update` call site at 0x6C8DD0 (not traced; the job mode's job is the likely one `[I]`)
   test it through 0x74E510 and skip the call while it is non-zero; the frame function (0x72552D) and the hold's own
   decrement (0x5975A9) are the other two callers of the test. One function
   changes it: 0x769FB0 (`InterlockedIncrement` for true, `InterlockedDecrement` for false); a reset (0x51AFD0)
   sets it to 0. No other `.text` instruction names the address.
4. **Who holds and who releases** `[C]`. The only increment is in the EXE's handler of
   `ICvEngineUtility1::GameplayDiplomacyAILeaderMessage` (engine utility vftable 0x9EA718 slot 184 -> thunk 0x605CB0
   -> 0x51B1E0), on the branch that shows the leader screen: an AI leader's message to the human **holds the game
   update until the leader screen is left**. The only decrement is in a method of the leader-head scene class
   (vftable 0xA1DAE0 slot 2, 0x597590; the class's strings are "Leaderheads are disabled!" and "THERE IS NO SCENE
   LOADED FOR THIS LEADER!!"), which drops the hold only if it is set. Lua's `UI.RequestLeaveLeader` (the call EUI's
   `LeaderHeadRoot` `OnClose()` makes, `run-and-drive-the-game.md` 5) goes to a method (0x5DB0E0) of the same
   diplomacy manager that took the message `[C]`; that this path reaches the decrement is `[I]`.
5. So in stock the rule is: **the game-core thread calls `Update` whenever the main thread's frame asks for it and
   no leader screen holds the game** `[C]`. An AI turn with a message to the human pauses at that message until the
   human (or the harness's diplomacy answerer) closes the screen. A hold that nothing releases is a permanent stop of
   `Update`, with the frame loop, the UI's per-frame DLL reads and the renderer still running, which is what 0317 saw.

## 1. The thread object [C]

One object of 0x44 bytes, pointer at **0x2DD202C** (created and started by the request 0x53AF10 on first use,
stopped and freed by 0x474120 at game exit). The fields used here:

| Offset | Meaning |
|---|---|
| +0x00 | vftable 0xA55BA0 (slot 1 = the step 0x4D8BF0) |
| +0x04 | started |
| +0x07 | stop requested |
| +0x08 | the loop looks at the suspend byte while this is set; the constructor sets it (corrected 2026-12-22, 5937; was "running (the loop runs while set)") |
| +0x0C | critical section guarding +0x34 |
| +0x28 | exit semaphore, count 0 at the start: the thread releases it on its way out, the stop waits for it (5937) |
| +0x30 | thread id |
| +0x34 | suspend requested: set by 0x82A250 (the step calls it at its end), cleared by 0x82A320 (with `ResumeThread`) |
| +0x38 | thread handle (the one the loop suspends) |
| +0x3C | semaphore handle: the step waits on it (infinite) before `Update` and releases it after |
| +0x40 | update pending: set to 1 by the request, decremented by the step after its `Update` (or after skipping it) |

The thread procedure 0x82A360 goes round in this order: it reads the suspend byte under the lock and suspends itself when the byte was
set; then it leaves for its exit path when "stop requested" is set, else it runs a step (corrected 2026-12-22, 5937: only "stop
requested" ends the loop, not +0x08). The step: wait on the semaphore; take the game (`ICvGameContext1::GetGame`, the first
call the thread makes, `load-sequence.md` 6); if the hold counter is 0, call `ICvGame1::Update` (vtable +0x120, the
call whose return address 0x4D8C4A appears in 9036's dump, `proxy-design.md` 18.1); decrement +0x40; release the
game; request the suspend; release the semaphore.

The request 0x53AF10 has three modes, chosen by two bytes of its object ([[0xCC8E74]+0x1460]+0x398/+0x399) and a
worker-thread count (0x81D870 returns 0x6196D54, the count the Granny pose pool is sized by, `addresses.md`; synchronous when it is below 2): synchronous on the main thread (the hold test, then `Update` directly), a job on the job
set at 0x2DD2030 (counter 0xC936EC), and the thread above. Which mode a run uses was not read from its object;
the thread mode is the one in use in 0317's runs, since its object exists and its thread is the one in the dumps
`[C]`.

## 2. The hold in detail [C]

- **Increment** (0x51B1E0, `GameplayDiplomacyAILeaderMessage(player, diploUIState, text, animation, data)`, 5 stack
  arguments): it returns at once on two game-state checks (virtual calls on the game; not identified); formats the
  text into a 1 KB buffer; when no leader is current (`[manager+0x1E4] == -1`) it makes the caller's player current;
  then it asks the game (the call at vtable offset 0xD4, the DLL's `isNetworkMultiplayerGame`). **Not a network game:** it posts a record of type
  **0x97** (made by 0x482FE0, payload state 3) into queue B, the DLL's queue of shown messages, with flag bit 1, the barrier
  (`../05-graphics-composition/combat-choreography.md` 3.2), and **increments the hold**. **A network game:** it puts the record in
  the other queue (0x492830), without the barrier and without the hold. *(Corrected 2026-12-19 by ticket 5819 `[C]`; was "marks an
  entry of the popup state table at 0x2A10E08 (state 3, flag 2)" / "at 0x25FF080", and the query "on a UI object".)* A
  message for a player that is not the current leader is queued (list at `[manager+0x1E8]`). The manager is
  `[[0xCC8E74]+0xD0]` (the thunk 0x605CB0 loads it).
- **Decrement** (0x597590, leader-head scene class slot 2): if the hold is set, decrement it; then reset the leader
  scene and call a method of a member at +0x5A4.
- **Reset** (0x51AFD0): zeroes the hold and the fields at 0x2DE0440-0x2DE0448 and re-initialises 64 entries of 0x18
  bytes at 0x2DDFE40 (a per-player-slot table, indexed by slot 0-63 and stepped by the per-frame slot poll 0x6A1DC0;
  corrected 2026-11-15 by epic 0334 / 4257, was "a per-leader table"; `research/03-dll-engine-boundary/player-limits.md`
  3.1 lists its 14 other referencing functions) `[C]`.
- **The leader-head class's per-frame method** (slot 3, 0x6A36A0) shows "Leaderheads are disabled!" when bit 9
  (LeaderHead, 0x200) of the mask it keeps at +0x718 is clear, and "THERE IS NO SCENE LOADED FOR THIS LEADER!!" when
  the leader-scene pointer **0xDA8F8C** is 0; bit 12 (Particle) gates a further part of it.

- **What the 0x97 record means for shown fights** `[C]` (ticket 5819). It waits for every fight posted before it, so in single player
  a leader's screen never opens over a running fight; and no fight posted after it starts before it has been taken. The frame that takes
  it changes the application to the leader state, whose frame method runs no world update and no `UpdateViews` until the screen is left
  (0x5DB0E0); a second leader's message, the deal window and the human's own click use the same state. So a fight posted after
  the message starts after the screen: `../05-graphics-composition/route-s-outer-bound.md` 15.

## 3. Addresses

| VA | What | Mark |
|---|---|---|
| 0x82A360 | game-core thread procedure (the Win32 start address `CivilizationV_DX11.exe+0x42A360`) | C |
| 0x82A250 | thread: request suspend (sets +0x34) | C |
| 0x82A320 | thread: resume (clears +0x34, `ResumeThread`) | C |
| 0x82A1F0 | thread: exit path (called at the loop's end) | C |
| 0x4D8BF0 | the step: semaphore, `Update` unless held, pending--, request suspend | C |
| 0x53AF10 | update request from the main thread's frame (three modes) | C |
| 0x53B021 | its synchronous path (`Update` on the caller's thread unless held) | C |
| 0x7258E5 | the frame function's call of the request (behind a frame-time accumulator) | C |
| 0x474120 | stop and free the thread object (callers 0x449E5B, 0x47B842) | C |
| 0x2DD202C | pointer to the thread object | C |
| 0x2DE044C | the update hold counter | C |
| 0x74E510 | "is the update held" (callers 0x4D8C36, 0x53B026, 0x5975A9, 0x6C8DD0, 0x72552D) | C |
| 0x769FB0 | hold(bool): increment or decrement | C |
| 0x51B1E0 | `GameplayDiplomacyAILeaderMessage` handler (via thunk 0x605CB0, engine utility slot 184) | C |
| 0x482FE0 | makes a record of type 0x97 (the change to the leader state) in queue B | C |
| 0x597590 | leader-head class slot 2: drops the hold | C |
| 0x6A36A0 | leader-head class slot 3: per-frame, the two debug texts | C |
| 0xA1DAE0 | leader-head scene class vftable | C |
| 0xDA8F8C | current leader scene (0 = none loaded) | C |
| 0x5DB290 | `UI.RequestLeaveLeader` C function (calls manager method 0x5DB0E0) | C |

## 4. Corrections to other files

- **The game-core thread's start address is RVA 0x42A360, VA 0x82A360** (2026-11-15). `load-sequence.md` 6 and
  `proxy-design.md` 15.3 write it as `CivilizationV_DX11.exe+0x42A360`, which is right (module-relative, like the
  main thread's `+0x527035`); `disable-systems-and-masks.md` ("Why the models are dark red in D33") and the increment 3 sheet (4.2) write `0x42A360` as
  if it were a VA. In the dump the EXE is at 0xFF0000 and the thread's start is 0x0141A360.
- `proxy-design.md` 18.1 puts the `Update` call from 0x4D8C4A on the "main thread": 0x4D8C4A is the return address
  inside the game-core thread's step (0x4D8BF0), so that stack was the game-core thread's `[C]`.

## 5. Not verified

- Which UI query decides between the holding and the non-holding branch of 0x51B1E0, and what the two early checks
  are.
- That `UI.RequestLeaveLeader` (or `Events.LeavingLeaderViewMode`) is what reaches the decrement 0x597590; and
  where the EXE raises the Lua event `AILeaderMessage` (its two name strings, 0xA377E0 and 0xA58190, are only
  referenced from registration tables).
- ~~Whether the step thread keeps being resumed (and skips `Update`) each frame while the hold is set~~ answered by
  4656 (2026-11-16, section 6): it is resumed once per update tick, not per frame, and skips `Update` [C].
- The job mode and the synchronous mode were not seen in use.

## 6. What paces the update requests (tickets 4656 and 4661, D165)

4656 (impl-4656, 2026-11-16 23:25-23:55 EST, workstation, static reading only) read the Steam EXE `CivilizationV_DX11.exe`
(SHA-256 `b2ce96ae...0c88e`, TimeDateStamp 0x546CD0A8, **ImageBase 0x400000**; every address here is a VA at that
base) with cdb 10.0.26100, one 0317 stall dump for a heap object's vtable, and the DLL fork at 04b1211b. 4661
(impl-4661, 2026-11-17 00:18-00:56 EST) checked it live with a read-only poller (`perf/turnstudy/pacing/poller.py`,
ReadProcessMemory about every 1 ms, no write, no hook) on the workstation: c5h-a, window cloaked, S2i on the M save
(TS0438-M-T150) turns 151-153, statistics logging on, shared machine, one run, grade C. Behaviour only, nothing from the
EXE (D83). The working notes are `perf/evidence/0437/4656/update-pacing.md` (static) and
`../08-performance/turn-time-study.md` "The pacing poll" (live); what the pacing costs a turn and the amelioration
options are in that file's section "What paces an AI turn in the client (D165)".

### 6.1 The tick [C, L]

- `GameViewState::Update` 0x7253E0 (vtable slot 3, called from the app frame at 0x4B4087) adds the frame's `dt` to the
  float **0xCCF91C** (`.data`) each frame. When it exceeds the threshold, the return of `ICvEngineUtility1::getSecsPerTurn`
  (slot 102 of the engine utility object `[[0xCC8E74]+0x1460]`, vftable 0x9EA718; function 0x704B60, which returns the
  `.rdata` float 0x9E402C = **0.1**; the frame's call returns to 0x7258C1 [C, L by 4662's caller tally]), the frame calls the update request 0x53AF10 (at 0x7258E5) unless a skip
  condition (6.2) holds, and sets the accumulator to **0** in both cases [C]. So a request can come only on a tick,
  every N frames with N the first n where float32(n x dt) > 0.1: 7 frames at 60 fps (0.117 s), 3 at 30 fps, 13 at 120
  fps; at most about 8.6 requests a second at 60 fps; a skipped tick is lost [C].
- 0x9E402C is a compiler-pooled constant named by 50 `.text` instructions and lies in a read-only section: it is not
  a place to change the interval [C].
- Live: every request came within 3 ms of an accumulator reset, 75 of 75; 3.7 ticks per request period on average,
  2.7 of them lost; frame rate 43.8 fps [L].
- No accumulation at all that frame when `GameViewState+0x1C0` is clear, the byte 0x2DD2F5E is non-zero,
  `ICvGameAsynch1::IsFinalInitialized` is false or `ICvGameContext1::IsGraphicsInitialized` is false (load and exit
  states [I]) [C].

### 6.2 The skips [C, L]

1. **An update is pending** (`ICvEngineUtility1::IsGameCoreExecuting`, slot 233, 0x603580: the thread object's `+0x40`
   > 0, section 1): every tick while an `Update` runs is lost [C].
2. **The first turn-active player changed and queue B is not empty** (AI turns only): the frame scans player slots
   0-63 for the first alive, turn-active player; when that differs from the player kept in the heap field
   **`GameViewState+0x8CC`** (GVS = `[[0xCC8E74]+0xC0]`, vtable 0xA20908) and queue B (`0x2A10E08 + 0x4C x [0x2A10200]`,
   test 0x4FB9F0) holds records, the request is skipped and +0x8CC kept; otherwise +0x8CC takes the new player [C].
   Live: queue B emptied 0-5 ms (median about 1 ms) before the frame accepted the next player in all 57 periods
   where the poll saw it empty [L].
3. **The AI-turn flag turns true while queue B is not empty**: a per-frame flag (true unless the active player is a
   human whose turn is active, or the game is paused or over, or the hold 0x2DE044C is set) is compared with the byte
   **0x2DE0447** (set through 0x50A170); the flag is also the request's argument [C]. Live: 0x2DE0447 is 1 from the
   frame's acceptance of the next player to the end of that player's `Update`, 0 from there to the next acceptance,
   and 0 in the human's turn [L]. *Refined 2026-11-17 by 4665 (`perf/evidence/0437/4665/notes.md`):* skip 3 does not
   wait on its own. In stock the byte drops in the first frame after an AI `Update` because skip 2 fires there and
   clears the per-frame flag; the byte's 1 -> 0 transition (0x50A170: queue B's flag 0x2A10F00 released, a 0x60-byte
   record posted to queue B) follows from that, and the 0 -> 1 transition at the acceptance (the flag taken, the
   counter 0x2DE0448 +1, InterfaceBuddy 0x401C80(0)). While an `Update` is pending the frame neither scans nor
   transitions (its flag := the byte) [C]. In 4662's samples the byte dropped a median 8 ms after the `Update`'s end
   in 299 of 300 cases [L]. So when +0x8CC already holds the next player, neither skip fires and the byte stays 1
   through the AI turn (D165 option 2, `../08-performance/turn-time-study.md` "Option 2 built").
4. **Once per game turn** a start-of-turn step (the turn kept at 0x2DE0440 against the word at 0xC98DE4) may send a net
   message through `[0x2DE0454]` and skip that tick [C path, I meaning]. Live after a load at turn 150: 0x2DE0440 was
   -1, then 150 from that turn's change; 0xC98DE4 was 150, then -1, so neither is a plain game turn [L].
5. **The hold** (section 2): with 0x2DE044C set the frame still sends the request once per tick (argument 0) when no
   update is pending and the step skips `Update`; this answers section 5's open question [C].

### 6.3 Queue B waits for the `Update`, so an AI turn is serial per player [C, L]

- The app frame pumps queue B (0x785AF0 at 0x4B4029) **only while no `Update` is pending** (the test at 0x4B3FF4);
  queues A and C and the 4 MB queue are pumped every frame [C]. Records the DLL posts during an `Update` (moves,
  combat, damage, deaths) start to be dispatched only after it ends.
- The DLL plays one AI player per `Update` (`CvGame::update` -> `updateMoves` takes only the first active AI player;
  AI mission timers are 0) [C, DLL source], so an M turn is 25 `Update` calls (8 civs, 16 city-states, barbarians) [L].
- Per AI player: **P = U + D_B + T_tick** in series: U the `Update`, D_B the drain of that player's queue-B records
  (only after U), T_tick the wait for the next tick [C]. Live per M turn (mean of 3, 12.39 s): U 5.28 s (43 %),
  D_B 5.92 s (48 %), T_tick 1.20 s (10 %) [L, grade C, one run on a loaded workstation].
- *Added 2026-11-17 by 4672:* D_B is frames, not handler work: the pump's dispatch loop is 0.56-1.2 s of 4.1-6.9 s per M
  turn; the move rule lets one keyed record per unit through per frame and holds every flag-bit-2 record behind a
  blocked one, and `GameplayUnitEmbark`'s six records (flags 0x5) serialise the queue. Layout of a half and a record,
  the pump's steps and the record types: `../08-performance/turn-time-study.md` "What the drain is made of" [C, L].
- *Added 2026-11-17 by 4675:* the move applies that rule only while queue B's ordering byte `q+0x30` is 1; with 0 every
  record of the write half moves in one pass, in posting order. The byte is written only by LoadGameState::Update
  0x403170 (0 at the load's start, 1 at a later state), never by the pump, the move or the frame [C]. D165 option 4
  clears it for the AI turn's end-of-phase drain (`../08-performance/turn-time-study.md` "Option 4 built").

- *Added 2026-11-19 by 0571:* the pump test is not the only gate: queue B's write half never shrinks while the AI-turn byte
  0x2DE0447 is 1, even with no `Update` pending [L, oldpc, pin batch 5, about 1 ms poller]; so holding the next AI request
  cannot drain it. The working form (D165 option 2 value 2, off by default) leaves +0x8CC unwritten at a gap with more than
  100 undispatched records and clears the ordering byte (option 4): `../08-performance/turn-time-study.md` "Option 2 value 2".

### 6.4 What a fix may and may not touch (D165, D83, CEG)

The tick constant 0x9E402C (`.rdata`) and the skip tests (instruction bytes) are out of bounds. The heap field
`GameViewState+0x8CC` (option 2) and a copy of the heap object's vtable 0x9EA718 with a different slot 102 (option 3)
are heap data and a heap vtable pointer, the means D165 allows; neither is implemented (design:
`../08-performance/turn-time-study.md`, D165 section). *(Corrected 2026-11-17 by 4675: options 3, 2 and 4 are
implemented, tickets 4662, 4665, 4675; option 4 writes queue B's ordering byte `q+0x30`, plain `.data`.)* The "several AI players per request" option deadlocks the
windowed client (4660, not merged): UI Lua on the main thread needs the gaps between `Update` calls.

## 7. The lost wake-up: a freeze inside the stock code (K86, ticket 5811; found by 5768, 2026-12-19) [C, dump; L for the run]

**The order [C, read from the code in the dump of build 26577625; section 1 describes the same steps on 4390913].** After `Update` the
step (a) decrements "update pending" (+0x40, interlocked), (b) releases the game object (its vtable +4), (c) sets "suspend
requested" (+0x34) inside the critical section. The loop then reads +0x34 inside the critical section, leaves it, and calls
`SuspendThread` on itself. A request sets pending from 0 to 1, clears +0x34 and calls `ResumeThread`; it returns at once while pending is 1.

**Gap 1, the one that was hit: a request between (a) and (c).** It finds pending 0, sets it to 1, clears the byte and resumes a thread
that is not suspended, which does nothing. Then (c) sets the byte again and the thread suspends itself. Every later request
returns at once, so no `Update` ever runs again. End state: pending 1, byte 1.
**Gap 2, same loss, from the code only [C code, never seen]:** a request between the loop's read of the byte and its `SuspendThread`. End
state: pending 1, byte 0. A remedy must cover both. The critical section guards the byte, not the sequence.

**The dump's values [C].** Pending = 1, suspend requested = 1, the update hold (section 2) = 0, the thread inside its own
`SuspendThread`, called from the loop. The thread object is the argument of the thread procedure (the first argument on the stack below
`BaseThreadInitThunk`); `dd <object>+34 L4` gives the byte, the two handles and pending. That works on any build without an address
table. (cdb prints "Suspend: 0" for every thread of this dump; that field says nothing here.)

**The run [L].** Hotfix 0.1b9h2 on a VP 5.5.1 test copy, EXE build 26577625, save HUGE_0350, the human's turn 350. Last Lua request
answered (it needs an `Update`): 01:37:57 EST; the next one, the harness's stop at 01:38:24, never was. In between the test driver had only taken a picture,
moved the pointer over the minimap and zoomed with the wheel. The proxy's once-a-minute line from that thread (due 01:38:51) never came.
No turn processing, no autosave, no leader screen, no fight. The main thread went on drawing for eight minutes (in the dump of
01:45:47 it stands in the compositor's frame wait). No box came. The game ended at 01:46:45 through the diagnosis itself, see below.

**Not known** (the first point answered 2026-12-19 by 5811, section 8.1: little in the mean). Whether the patch widens gap 1: (b) passes
through the proxy's wrapper of the game object, and its time there was not measured against stock. How often it happens: once in all of 5768's games. The proxy's source is the same in 0.1b9h1 and
0.1b9h2, so it is no regression of the hotfix. The server's threads at that moment were not read (the dump was deleted).

**How it looks to a player [I]:** the map lives and can be moved, End Turn does nothing, no message. **Telling it from others:** a leader
screen's hold has a hold counter above 0 (section 2); K84's autosave freeze has its threads in lock waits.

**TRAP: dump the EXE first, twice, and the server last [L].** A full dump of the EXE took about 20 s (2.2 GB). The server's (15 GB) took a
minute, and after 30 s without a frame the patch ends the game (`server-hung: no-frame`).

## 8. The lost wake-up repaired: the proxy's watch (K86, ticket 5811, 2026-12-19)

impl-5811, workstation, from the same dump and logs as section 7, the code and an offline stand-in; no game was run.

### 8.1 What section 7 leaves open

- **The thread was not inside a step [C, dump].** The step semaphore's count is 1 (the step gives it back last), started 1, stop
  requested 0, running 1, the critical section free. So the state is final: nothing is left running that could end it.
- - **`Suspend: 0` in the dump says nothing, shown [L].** On the stand-in in the same stuck state the live view (`cdb -pv`) gives the
  stuck thread `Suspend: 2` (1 its own, 1 the debugger's) and the other thread 1; the dump that the same cdb session writes with
  `.dump /ma` gives 0 for both. To see the count, use `~*` in a live `-pv` session, not the dump.
- **The step sets pending to 1 by itself when it finds 0** (a compare-exchange at its start) [C]. A thread resumed without a
  request would so run an `Update` nobody asked for; a repair may resume only while a request is pending.
- **What a loss needs [C code, I for the rate].** The main thread asks `IsGameCoreExecuting` at the start of the frame's player scan and
  gives the tick up when it is true; between that test and the request it takes the game twice and scans the players. The
  game-core thread must be held up inside the gap for that long, so a loss needs a preemption there.
- **The patch's part.** The release (b) is the proxy's: giving back the thread's last local lock crosses to the server
  (`kRt_LockSync`), mean 0.18-0.26 us in most live runs, 1.0-2.9 us in three (`server/evidence/2700/live*/`,
  `perf/evidence/5044/cover-2c96`) [L]. The gap grows little in the mean, but now also depends on a thread of a second process being
  scheduled, and `AiUpdateTickMs = 0` gives more requests per AI turn [I]. Moving the crossing in front of (a) would narrow the
  gap and not close it, so it stays where it is.
- The gap measured on the stand-in (decrement to the `SuspendThread` call; the release made longer by a spin) [L]:

| The release made longer by | median | p99 | p99.9 | max | lost when the next request comes at once |
|---|---|---|---|---|---|
| 0 us | 0.70 us | 1.9 | 9.9 | 116 us | 10 of 500 |
| 1 us (the proxy's crossing, its slow case) | 1.80 us | 2.9 | 12.2 | 127 us | 222 of 500 |
| 3 us | 4.30 us | 33 | 146 | 1143 us | 232 of 500 |
| 30 us | 31.0 us | 42 | 211 | 479 us | 241 of 500 |

  (20,000 steps per row, workstation with other work running, 2026-12-19 02:53 EST, so the tails are the machine's.) The last column is the
  worst case, a main thread that only waits for pending to fall; the game's frame asks far later than that. Read it as: the gap is
  real in every row, the release's crossing widens it by its own length, and a held-up thread makes it a hundred times longer.

### 8.2 The repair: `proxy/src/proxy_core_wake.cpp`

**What a player gets: a pause of about a quarter of a second in place of a game that stands for ever.**

No write to the EXE and no address of it (D228). Once per frame on the main thread (the UI bridge's frame hook) the proxy asks the
EXE's own `IsGameCoreExecuting`. When the answer has been yes for 250 ms of running frames (a frame counts 50 ms at most, so five
frames at least) and no `Update` has begun, ended or is running, it calls `ResumeThread` on its own handle of the game-core thread
(a duplicate made once per thread at its first `Update`, closed when the thread has ended or a new one takes over). The count that
the call returns decides: 0 = the thread was not suspended, the call did nothing, no line, asked again after another 250 ms without a
limit; 1 or more = `core wake: LOUD: lost wake-up number N ...` (the first 20, then every 100th). On an unknown EXE build the watch
is off with one line.

Why it cannot add an `Update` [C code]: the requests, the EXE's own resumes and ours are all made by the main thread, so none is under
way while the watch looks; pending 1 with the thread suspended then exists only after a lost resume, and the step serves exactly the
request that stands. The byte may stay as it is: the thread sets it itself before it reads it. A network game sees the same `Update`s
in the same order, later by the pause.

Others that suspend this thread:

| Who | With the watch |
|---|---|
| the proxy's stop of its worker threads (`proxy_thread_stop.h`: shutdown, unload) | touches the proxy's workers only; the watch is stopped for good first (`Stop` is the first act of `Shutdown`, and runs in the detach) |
| the proxy's log queue (`proxy_log_queue.h`, `Look`) | suspends a lock's owner for an instant to read its count. If the watch takes that count away, the queue's own `ResumeThread` finds 0: no effect but one LOUD line too many, and only after 250 ms without an `Update` |
| a dump helper, a debugger | stops the main thread too, so the watch does not run; a single thread frozen by hand in a debugger while a request is pending would be let go after 250 ms [I] |
| a hook library of another program | suspends for moments; the same as the log queue [I] |

Where the frame hook runs: each time the EXE raises `Events.LocalMachineAppUpdate` in the InGame context: on the map, in the strategic
view (`disable-systems-and-masks.md` [L]), with screens open (`proxy-design.md`, DiploTrade [L]). **Not** behind the load screen (the
EXE raises the event only once the game is shown): a loss there is repaired in the first quarter second after it, if the load screen
can be left without an `Update` [I]. In a minimised window the event goes on too [L, section 8.3].

The stop at a game's end is covered since 2026-12-22 by a second watch: section 8.4 (ticket 5937). Until then this paragraph said "not
covered", and that the stop "takes the semaphore"; it takes it and gives it back at once.

**Telling this freeze in a report:** before the repair, `vpproxy.log`'s minute lines of the game-core thread stop while the main thread's
go on, with no line of a server that hangs. With it, the report's `[session]` has `EXE game-core thread <tid>: Updates begun ...
lost wake-ups repaired N`, and each game ends with `core wake: ... ran N Updates; lost wake-ups repaired N` (also with 0).

### 8.3 Proof

`proxy/tests/core_wake/test_core_wake.py`: a stand-in with the same object and the same order of steps, two gates that hold the
thread in either gap. 2026-12-19 02:53 EST, 11 of 11, 235 s with 180 s of random runs:

- Without the watch: the game stands in both gaps (300 of 300 requests over 1.5 s refused, 0 steps run).
- With it: 42 of 42 checks in the proxy's toolchain and under ASan: the dump's state reached (pending 1, byte 1; gap 2: byte 0), woken once
  after 256 ms of 16 ms frames, the standing request served once; a long `Update` and a leader's screen leave the watch quiet; a thread
  just before its own suspend is tried again without a limit; a main thread that stood for 30 s; the clock's wrap; a suspend count of
  2; a second game's thread; nothing after `Stop`; an unknown EXE.
- Both gaps at random, 180 s, 18 games: 7,510 requests made, 7,510 steps run, 0 steps without a request, 574 lost wake-ups repaired,
  longest standstill 558 ms.
- The proxy builds, and its suites the change touches pass: ui_bridge 9/9, report_nonfatal 14/14, turnstatus 9/9, thread_stop 7/7,
  log_queue 41/41, test_proxy_rt 262/262 (it loads the built proxy with a real
  server and takes it down again).

**In a live game [L]** (2026-12-19 03:58-04:07 EST, hidden test copy c5h-551-a, EXE 26577625, 0.1b9h2's standard files with only the proxy
changed: 0.1b9h2's cut 51ff1e4a6 plus this repair; `server/evidence/5811/`, predictions written before): two games in one process, the
proxy booted twice. Game 1 (Huge, turns 350 to 355): `core wake: on`, three turns, a leader's screen for 8 s, the strategic view, the window
minimised for 33 s with a whole AI turn inside, Exit to Main Menu: `shutdown: ... ran 1234 Updates; lost wake-ups repaired 0`. Game 2 (Tiny,
two turns, exit by `UI.ExitGame`): 327 Updates, 0 repaired. No LOUD line, so no false wake-up. The event that runs the frame hook went on
in the strategic view and in the minimised window (1,484 times in about 33 s).

**Not proven:** the repair acting on a real loss in a game: it has been seen once in all games and cannot be forced there without touching
the EXE.

### 8.4 The EXE's stop at a game's end (ticket 5937, 2026-12-22)

impl-5937, from a decompile of build 4390913 (Ghidra, headless). Build 26577625 is not decompiled: the stop, the loop, the exit path, the
step, the request, the resume and the barrier are equal there outside the relocated operands (whole-function compare of the two golden
copies), and the instructions that use the offsets +0x04, +0x07, +0x08, +0x0C, +0x28, +0x30, +0x34, +0x38 and +0x3C are equal as they stand [C].

**What the stop (0x474120) does, on the main thread [C].**

1. The barrier (0x76EC50, then 0x5495F0): it waits without a limit for the step semaphore and gives it back at once. A running step has
   ended then; a request whose step has not begun is not waited for.
2. It reads the suspend byte under the object's lock.
3. Byte 1: it sets "stop requested" (0x82A1C0), clears the byte and resumes the thread. **Byte 0: it sets "stop requested" and resumes
   nothing.**
4. It waits without a limit for the exit semaphore (+0x28), which only the thread's exit path releases. It holds no lock meanwhile.
5. It frees the object.

The thread looks at "stop requested" only after its look at the suspend byte (and the suspend, if any), before the next step.

**Three ways in which the thread sleeps and the main thread waits for ever [C code; never seen in a game]:**

| Way | What happened | Bytes while it stands |
|---|---|---|
| 1 | The game's last request was lost in gap 2 (section 7), and no further frames came for the watch of 8.2. The stop finds byte 0 and resumes nothing: a certain hang, with no second coincidence | byte 0, pending 1 |
| 2 | The stop's own resume falls between the thread's read of the byte and its `SuspendThread` | byte 0, pending 0 |
| 3 | A thread resumed by the last request looks at "stop requested" just before it is set, runs one more step and suspends itself | byte 1, pending 0 |

A request lost in gap 1 does no harm here: the byte is 1, so the stop resumes the thread. Way 1 is the likeliest [I]. Ways 2 and 3 need the
thread held up from the last frame to the stop, and leaving a game (0x580C50) begins with the same barrier and then takes the world
down before the stop comes.

**Where the stop stands against the proxy's end:**

| Caller | Order |
|---|---|
| the DLL reload (0x47B1D0), part of the EXE's change of its active DLC and mods [C]. Exit to Main Menu unloaded the proxy in 5811's live run [L] | the stop, `Uninit`, `SetDLLIFace(NULL)` (the proxy's shutdown, about 1 s), `FreeLibrary` |
| the application's end (0x77E580) [C] | `Uninit`, `SetDLLIFace(NULL)`, **then** the stop, `FreeLibrary` at once |

A watch that ended with the proxy's shutdown would miss the exit to the desktop.

**The repair (`proxy_core_wake.cpp`, a thread of the proxy).** The first frame after a new game-core thread's first `Update` starts it, on a
known EXE build only. Every 250 ms it reads the thread object. When "stop requested" is set at two looks in a row and the thread still
lives, it calls `ResumeThread` on a handle of its own, once per look. Count 0: the call did nothing. Count 1 or more: the thread goes to its exit
and the EXE goes on; one line `core wake: LOUD: a lost wake-up at a game's end ...` names the way and the bytes.

- **Why a thread other than the main one may resume here.** 8.2's argument rests on the main thread making every resume. Here "stop
  requested" is set, and a thread that leaves `SuspendThread` then goes to its exit, never into a step [C]. Only the stop sets it. In a
  menu, a load or behind a box it is 0 and the idle thread is left alone.
- **No address, no write (D202, D228).** The object is the value of one of the game-core thread's TLS slots [C]. That thread looks for it at its
  first `Update`: the thread id and the thread handle in it must be its own. Not found: one line, and the stop is not watched.
- **The object's end.** The EXE frees it only when the thread is past its last suspend. The watch reads through `ReadProcessMemory`: freed
  memory gives an error, reused memory at worst a wrong value, and a resume then does nothing.
- **Who else suspends the thread:** the table in 8.2, and MinHook's freeze in the composite. A dump of the EXE, from outside or by its own
  crash handler, stops the watch's thread too. While the proxy writes an error report, and for good once its crash filter has recorded a
  crash, the watch stands still.
- **The unload.** The watch ends by itself with the game-core thread. Otherwise the detach waits (`proxy_thread_stop.h`) until the watch's thread has
  only its `ExitThread` left to run and stands outside the image, 2 s at most; then it stays suspended for good and never runs unmapped code.
  It takes no lock and writes no line (the main thread writes the LOUD line, in the shutdown or the detach), so nothing can wait for it.
  **A thread that has not begun yet is the exception [L, stand-in, 2026-12-22].** `proxy_thread_stop.h` suspends it at once, on the ground that
  it only waits for the loader lock. Under ASan an unload hung for ever that way: `cdb` showed the suspended thread in ntdll's start of a
  thread and `FreeLibrary` waiting for an ntdll lock; that the thread held it is [I]. So the first frame waits until the watch's thread runs, normally
  well under 1 ms. **If it does not run within 1 s**, the frame goes on, one line says that the stop is not watched in this process, no later
  frame or game waits or makes a watch again, and the late thread leaves without a look as soon as it runs. If it still has not begun when
  the DLL is unloaded, the gap is there as before. **Since ticket 5951 (2026-12-22)** the wait is in the header's `Start`, for all its
  users, with one second for the whole process; the lock is ntdll's on its list of thread variables (`proxy-design.md` 39.6).
  The price: if the resume did not free the EXE there is no LOUD line; an error report's `[session]` has `at a game's end 1`.

**Proof, on a stand-in only.** 2026-12-22, `proxy/tests/core_wake`, single unit builds in the proxy's toolchain: without the
watch the main thread still waits after 1.5 s in all three ways; with it the stop ends after 495 to 515 ms with one resume. The whole suite on 9d75ed361 (GAP 5937, #55423, 06:53 to 07:04 EST): 17/17, 312 s; 73 of
73 checks (42 of 5811, 31 new) in the proxy's toolchain and under ASan; 60 real `FreeLibrary` calls at six points of the watch's work in each of the
two, 63 ms at most, no thread left in the image; 180 s at random: 7387 requests, 7387 steps, 603 repairs, the longest standstill 273 ms. With
the watch's thread held for 20 s the unload ends after 2.0 s. The proxy built from the same commit (sha256 6bfd0d46...) passes thread_stop 7/7,
log_queue 41/41, report_nonfatal 18/18 and proxy_rt 265/265.
No live test can force the state, and it has never been seen in a game.

## Sources

Dumps (not committed, D83, D141): `F:/c5-64bit-work/0317/dumps/unitnomp-stall/c5h-e-x86-43908-20261115-011444.dmp`,
`.../unitnomp-stall-rerun/c5h-c-x86-19056-20261115-014359.dmp`, `.../unitnomp-stall/c5h-e-x64-48724-20261115-011517.dmp`.
Commands: `cdb -z <dump> -y <pdb folders> -cf <script>` (x86 cdb for the EXE dumps, x64 for the server's), scripts
using `~* k`, `!handle`, `dd`, `dds`, `u` and `s -d`; small Python scanners over the EXE file for `call`/`jmp` targets,
absolute-address operands and string references. The scripts lived in `C:/c5-64bit-work/0335/` (scratch, removed at
the hand-back). Engine utility slot numbers: `proxy/model/policy-table.tsv` (`slot_x86`), vftable 0x9EA718
(`proxy-design.md` 17.4).
