# The EXE's frame time: which clock each system gets, and its 0.2 s limit (ticket 5786)

Written 2026-12-18 by impl-5786 (account B), branch `task-5786` from main 74486980d. Reading only: the analysed project of
build 4390913 (headless Ghidra, read only) and a disassembly of the two golden copies; no game was run. `[C]` read in the code,
`[I]` inferred. Addresses are for build 4390913; section 5 is about build 26577625. The question came from ticket 5778: after
a long standstill of the main thread, does a stock fight jump ahead by the whole gap?

## 1. Answer

**No. A stock fight goes on where it stood.** The world's frame time is limited to **0.2 s** a frame in the EXE's own timer,
before anything of the world sees it, and what is above that is dropped, not made up later `[C]`.

| Main thread stood still for | A stock fight, in the first frame afterwards | Lost from the fight's clock |
|---|---|---|
| 0.5 s | moves on by 0.2 s | 0.3 s |
| 2 s | moves on by 0.2 s | 1.8 s |
| 20 s | moves on by 0.2 s; its 12 s / 20 s limit has also counted only 0.2 s | 19.8 s |

The table is arithmetic on code that was read `[C]`; it was not watched live after a made pause. One old live measurement fits it
(section 6).

## 2. The two clocks of a frame `[C]`

| | The app's frame step | The world's timer |
|---|---|---|
| Where | the app's frame function 0x4B3EA0 | object at `[0x5F54F38]` (Firaxis' FTimer class, made in 0x71E400, update 0x8DCDD0) |
| Source | `GetTickCount`, the difference to the last frame | `QueryPerformanceCounter` |
| Limit | **none** | **0.2 s** a step (the double 0.2 in `.rdata`, copied into the object at +0x38 by the constructor 0x8DCE60) |
| Given to | the current game state's frame method (slot 3), the UI manager, the audio | the world: section 3 |

How the world's timer makes a step, in this order:

1. It reads the time (or, when a fixed step is set, adds that step to its last time; off by default).
2. The raw step is the difference to the last update; the very first one is 0.
3. The raw step is multiplied by a speed factor (1.0 by default).
4. **A result above 0.2 s becomes 0.2 s.** There is no smoothing and no minimum.
5. The step is kept (+0x10) and added to the timer's total (+0x08). The "last time" is set to now, so the dropped rest never
   comes back, and the total, too, has only the limited steps in it.

**Nothing changes the limit.** All 26 code places that hold the global's address were read (a second global beside it is only ever stored): two
store the pointer, the others read the step or the total, run the update, or change the speed factor and the fixed step (a group of
key commands at 0x7603BF-0x760490: pause, faster, slower, fixed frame rate; whether a retail player can reach them was not read). None writes +0x38.
The reset that would restore the same 0.2 is not called from any of them. Both key settings come before the limit, so it holds there
as well. *(A copy of the pointer kept elsewhere would not show in this search `[I: none seen]`.)*

**One update a frame:** the in-game state's frame method (0x7253E0) updates the timer first and the world (0x6FBA80) afterwards.
Three more places update it: 0x5C6B20, 0x67D110 and the leader scene's frame method 0x6A36A0, which runs no fight.
The app runs only the current state's method, so while a leader scene is the current state the timer runs on and the fight
stands, without a gap to catch up on later `[C for the code, I that the scene is the current state for as long as it is open]`.

## 3. Who gets which step

From 0x6FBA80, which casts the timer's step and total to float and hands them on unchanged `[C]`:

| System | Gets | After a gap |
|---|---|---|
| the fight (combat simulation, loop 0x774FE0) | the limited step | 0.2 s |
| a unit's walk (0x42FA80 > 0x50EAC0 > 0x5024B0: progress along the path += speed x step) | the limited step | 0.2 s of walking |
| the figures' animation, wait timers and opacity of a unit (0x42FA80, 0x423D70) | the limited step, the total | 0.2 s; now `[C]` for the world's time, the live finding K6 of `unit-controller.md` |
| particles and projectiles (the `ParticleVisJob`, 0x6882A0, its step stored at GameViewState + 0x8C4) | the limited step | 0.2 s |
| camera glide, fog animation, cities, landmarks, waves, minimap, arrows, move path | the limited step or the total | 0.2 s |
| the interface (UI manager's 0x4567C0: the timers and animations of its controls) | **the app's step, no limit** | jumps by the whole gap |
| the audio system (0x446490) | **the app's step, no limit**; sounds that play run in real time anyway | the whole gap |
| the tick that asks for the DLL's `Update` (0.1 s, accumulator 0xCCF91C) | the app's step, no limit | one tick, the rest dropped (`game-core-thread.md` 6) |

**Between the timer and the fight** there is no second limit, scale or smoothing `[C]`: 0x774FE0 passes the step on, 0x571170 adds it
to the fight's clock (+0x20) and to its open step (+0x24), and the fight runs once when at least 0.001 s is open. One run takes the
whole open step, without sub-steps. So the fight's limits (12 s, 20 s for an air fight) are **not wall time**: below 5 frames
a second a stock fight runs slower than the clock on the wall, and its limit comes later by as much. At 1 frame a second a fight
of 5 s takes 25 s.

## 4. Compared with the patch

| Ours | Step after a gap G | Against stock |
|---|---|---|
| the server's figure clock (K6, `render/src/unitanim/clock.cpp`) | min(G, 0.2 s) | same |
| the server's fight clock (`FightClock::frame`, `server/src/units/srv_units_fights.cpp`) | all of G, also against its 12 s / 20 s | **looser: after 2 s its clock is 1.8 s ahead of stock's, after 20 s the fight is over** |
| the server's effects: particles, models, props (`server/src/effects/srv_trigger_stream.cpp`) | all of G | looser |
| the proxy's hold (5778, `kStandstillMs`) | at most 1 s, against its 22 s watchdog | no counterpart in stock: a bound for a hung server, not something the player sees |

*Built 2026-12-19 by 5798 (branch `task-5798`): the fight clock and the effects take min(G, 0.2 s) now; the hold keeps its 1 s step
but counts the server's own fight time (`../05-graphics-composition/route-s-outer-bound.md` 13). The table and the recommendation
below are the state before.*

**Recommendation (no code changed here):**

- **5778's 1 s step can stay as it is.** It decides when a server counts as hung, so it need not equal stock's 0.2 s.
- **The server's fight and effect clocks should take min(step, 0.2 s), as stock and as our own figure clock.** The fight then goes on
  where it stood, and one fight has one clock. Two clocks in one fight have caused trouble before: `unit-combat-server.md` 18.68
  (a shot 0.49 s late) and 18.81 (a strike that never played). A quick playback rate needs care: the figure clock scales the limit by
  the rate.
- **If that is done, the hold's step must go to 0.2 s in the same change.** Otherwise, below 5 frames a second, the hold's 22 s
  run out before the fight's own limit does: at 1 frame a second a fight of 5 s takes 25 frames, which the hold counts as 25 s.
  The route's other 22 s bounds that count from a fight's start need the same look. A hung server would then be noticed later
  at low frame rates (at 1 frame a second after 110 s instead of 22 s), unless the server's own sign of life is used for that.
- How urgent: low. It shows only after a pause or below 5 frames a second.

This answers the objection in `unit-combat-server.md` (the nuclear missile's note "Not changed, and why"), which kept the fight on wall
time because the EXE's 20 s limit was taken for wall time. It is not.

## 5. Build 26577625 does the same `[C]`

Compared by pattern between the two golden copies (2026-12-18): the timer's update is byte for byte the same; the constructor and the
fight's clock step are the same with addresses masked, and their constants are equal (limit 0.2 s, speed 1.0, fixed step off, 0.001 s);
the world update reads the timer's step and passes it to the fight loop in the same way; the global has 26 code places there too, and
none writes the limit. The walk, the particle job and the interface were not compared. The addresses stay local (D202).

## 6. A live measurement that fits

`community-melee-combat-stall.md`, case p-m1 (2026-11-18, build 4390913): a fight that normally takes 5.67-6.84 s took 11.84 s
when a window capture held the main thread. Two captures were 7.35 s apart instead of 2 s, so about 5.35 s were lost; 11.84 - 5.35 +
0.2 is about 6.7 s, a normal length. With an uncounted limit it would have ended in the first frame after the gap `[I: the pause
was not measured itself]`.

## 7. Commands

Ghidra: `bash C:/c5-64bit-work/keep/5457-ghidra-scripts/gh.sh <own project copy> <out> <who> Dec.java <file> d:8DCDD0 d:8DCE60 d:6FBA80
d:774FE0 d:571170` (about 11 s a call). The pattern comparison and the list of the global's code places: a short script over the two
golden EXE files (import slots, absolute operands, masked byte patterns). All output stays in scratch (D83).
