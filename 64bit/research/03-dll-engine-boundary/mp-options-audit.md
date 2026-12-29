# The patch's options in a network game: the audit (ticket 5434, epic 5393 T6)

**State, 2026-12-23: the offline part only (impl-5434, account A).** It traces the ten keys that `docs/OPTIONS.md` marks
"unknown" for network games to the DLL state each one can change. No game, build or test machine was used. The live
part (the `[L]` digest runs, the host value or stock value for any key that must match, `docs/BETA-TESTERS.md` and the
marks in `docs/OPTIONS.md`) is still open: section 5 says what it needs.

Marks: `[C]` read in the source named, by this ticket; `[C by <file>]` a `[C]` that another file of the knowledge base
records; `[L by <file>]` a live result recorded there; `[I]` inferred. Sources read: this repository at main
`c9bad09a54` (it contains `90b1ac6de9`, the brief's commit); the DLL at the x64 pin `1978330079` (deps/dll.lock,
`Release-5.5-221-g1978330079`), read in the kept copy `C:/c5-64bit-work/lock-source/197833007/src` (its README: the
lock's fingerprint `541339ad...`, 512 files). DLL line numbers below are at that pin.

## 1. What "must match" means here

A key must match when two machines of one network game that differ only in that key end with different DLL state: the
turn digest (`mp-oracles.md` 1.3: every player's, city's, unit's and plot's sync-archive variables plus the game's
random seed) or the deep save compare (oracle 4) would differ. A key is picture only when it can change nothing the DLL
computes, only what one machine shows, plays or how fast. A key that changes **when** this machine's own orders are sent
is still picture only: the order travels as a network message and runs on every machine (a player who clicks later).

## 2. What the ten have in common

`research/06-tooling-and-workflows/live-options.md` 2.5 (ticket 5667) gave the reason for "unknown": each of the ten
changes the length of something the game may wait on. The trace below confirms that this is their only way to the game,
and that no one of them makes a call that writes DLL state (`ExperimentBriefMovement` changes the DLL's answer on its way to the EXE; the server's unit feed only reads).

- **F1, the fight is decided before it is shown** `[C]`. `CvUnitCombat::Attack` (CvUnitCombat.cpp 3690-3722) calls
  `gDLL->GameplayUnitCombat` with the result already worked out and then `ResolveCombat` at once, whatever the picture
  does; the other attack paths do the same (`combat-on-the-product-path.md` 1, `[C by that file]`). The only value taken
  from the local machine is `setVisualizeCombat(isTargetVisibleToActivePlayer)` (3696-3704), which tells the EXE whether
  to animate. VP's DLL has no combat-end entry for the EXE to call (same file).
- **F2, mission timers count Updates, not time** `[C]`. `CvUnitMission::CalculateMissionTimer` (CvUnitMission.cpp
  2009-2079) gives an AI unit 0 and a human unit a small number from its mission data; the timer goes down by one per
  Update (304-308). No answer of the EXE enters it.
- **F3, no wall clock in the DLL's decisions** `[C]`. Every `GetTickCount` / `timeGetTime` at the pin: the random reseed
  of a new game, single player only (CvGame.cpp 11244-11248), the time played (CvPlayer.cpp 33818-33821), the load
  screen (CvMap.cpp 254-340), asserts (CvGameCoreUtils.cpp), the crash folder probe and the Wine window keeper
  (CvGlobals.cpp 2332, 3448-3490). The DLL's only call of `getSecsPerTurn` is the surrender mission's display time
  (CvUnitCombat.cpp 3602).
- **F4, the patch changes only when the EXE asks for the next Update in the AI turns** `[C by combat-choreography.md 12.3,
  L there]`. A fight or a walk that the EXE plays holds its record in the EXE's event queue B. At a change of the player
  whose turn it is, the EXE's frame does not ask for the next `ICvGame1::Update` until that queue is empty; in the human's
  own turn nothing waits. The nine timing keys shorten or lengthen those holds (fights, walks) or the tick between two AI
  Updates; what an Update computes is the DLL's (F1-F3).
- **F5, stock already runs each machine at its own pace** `[L by mp-oracles.md 2.9; C]`. In the first real pair (oldpc
  and laptop, 0.1b8h2) the DLL's Update counter `CvGame::m_iTurnSlice` stood at 533 on one machine and 586 on the other
  at turn 1. Which fights a machine animates depends on what its own human sees (F1), and a fight the local human watches
  in the AI turns is a barrier in queue B (`combat-choreography.md` 1, point 3). Frame rate also sets the 0.1 s tick. So
  a per-machine Update cadence is stock's normal state, not something the patch adds.
- **F6, the AI moves first, alone** `[C]`. `CvGame::updateMoves` (CvGame.cpp 9131-9435) processes one AI player per
  Update (`AI_unitUpdate`, 9238); humans are looked at only after `gDLL->allAICivsProcessedThisTurn()` (9165), the
  network barrier, and simultaneous-turn humans are made active only after the AI (9423-9433). Human orders run on both
  machines after a network turn slice that both have confirmed (`mp-transport.md` 2, `[L by that file]`).
- **F7, caches per Update** `[C]`. Some DLL caches are valid for one Update (`getTurnSlice()`): the path finder
  (CvAStar.cpp 626-634), deal item values (CvDealAI.cpp 925-927), culture influence trends (CvCultureClasses.cpp 3908,
  3944). They give equal answers on two machines as long as the same work falls into one Update on both, which F2, F3 and
  F6 give for the AI's work.
- **F8, unit walks and the local end of turn** `[C]`. `CvGame::unitIsMoving` (CvGame.cpp 13195-13198, the EXE's
  `ICvGame1::UnitIsMoving`, `pure-methods.tsv` row "conditional") stores the Update counter in the static
  `s_unitMoveTurnSlice`. It is read only for the **local** player: the turn timer's expiry waits 10 Updates after the last
  move (2191-2197), and so does the automatic end of turn (2405-2408). A shorter or longer walk therefore moves the local
  player's own end of turn by up to 10 Updates. That end of turn goes to every machine as `NetTurnComplete`: a later or
  earlier click, not a divergence.
- **F9, the fight's damage hook is called by the EXE at the call, not at the picture** `[C by tools/ifcat/evidence/5302/call-sites.tsv
  179-184]`. `ICvCombatInfo1::GetDamageInflicted` fires the Lua GameEvent `BattleDamageDelta` when `EVENTS_BATTLES` and
  `EVENTS_BATTLES_DAMAGE` are on (CvGameCoreStructs.cpp 346-388 `[C]`; both are 0 in VP's
  `NewCustomModOptions.xml` 854, 856 `[C]`). The EXE calls it inside its own `GameplayUnitCombat` / `GameplayCityCombat`,
  and route S takes its hold only after the EXE has served that call (`proxy/src/proxy_combat_hold.h`, "the take" `[C]`).
  So the number of calls does not depend on `ServerCombat` or on any fight-length key.

**The premise that is left, P** `[I]`: every input that changes DLL state from outside the DLL during a network game is a
network message that the EXE applies at the same point of the DLL's work on every machine, whatever each machine's Update
cadence. With P, all nine timing keys are picture only. Stock depends on P all the time (F5); the keys only move the
cadence within the range that stock machines of different speed and view already show. What would break P, and what the
live run would find: an order applied in the AI turns between two Updates (for example an answer to an AI's diplomacy
request, `CvDiplomacyRequests::DoAIMPDiplomacyWithHumans` runs at every Update, CvGame.cpp 1797-1800), or a UI script
that writes DLL state directly on a game event instead of sending a message (`mp-fault-causes.md` MP10 is a fault of
this family: interface queries that store a path in the unit). Either would be a stock fault that the keys make more or
less frequent.

## 3. The ten keys

Class: **must match**, **picture only**, or **needs a live run** (picture only by the code, resting on P). Default = the
patch's default (options table); release = the release's file (D375 keeps the release's own lines).

| Key | Default | Class | What it changes, and the code that decides it | DLL call made or changed |
|---|---|---|---|---|
| `[Renderer] ServerRenderer` | 0, release 1 | **picture only**, and it cannot differ between two machines that both play the patch | In a patch session (config.ini in the patch's configuration) the value 0 is refused: the game does not start (`proxy/src/proxy_options.cpp` `GuardWhy` 262-273, `OptionsGuard` 1060-1072; only the test switches `crashlogs\shell.helper` or `server_config=` pass) `[C]`. The patch switched off runs VP's own 32-bit DLL (`proxy_rt.cpp` `BootOff` 1787), another DLL that T6a's fields 1 and 2 already name. Its only path to timing is through `ServerUnits`: with 0 the server gets no unit lines (`proxy_shell.cpp` `UnitLines` 1986-1999) `[C]` | none `[C]` |
| `[Renderer] ServerUnits` | 1 | **needs a live run** (through `ServerCombat`) | With 1: server.cfg `render_units=1 ... render_units_positions=exe` and the Lua bridge's positions-only listeners, which only record (`proxy_shell.cpp` 1986-2020 `[C]`; `proxy-design.md` 24.6 `[C by that file]`). The EXE keeps its unit system and its walks; the server draws at the EXE's positions. Route S (`ServerCombat`) can arm only with 1 (`UnitLines`) | the server's unit feed reads only methods on the D30 purity list (`server/src/remote/srv_remote_feed.cpp` header `[C]`): no call that writes |
| `[Renderer] ServerCombat` | 1 | **needs a live run** | Route S: the proxy raises the hold counter of the EXE's `RunCombatSim` record after the EXE served the fight's call and lowers it at the server's OwnerEnd (`proxy/src/proxy_combat_hold.h`); while engaged, the EXE's own fight simulation is off (the Combat bit of the EXE's DisableSystems mask, `proxy/src/proxy_route_s.h`) `[C]`. So the server's fight clock, not the EXE's, decides how long the record holds queue B (F4) | none: the fight's result is final before the call (F1); the EXE's `GetDamageInflicted` calls are the same either way (F9) |
| `[Performance] AiUpdateTickMs` | 0 | **needs a live run** | Slot 102 (`getSecsPerTurn`) of a copy of the EXE's engine-utility vftable answers the option's tick only to the frame's call site, on the main thread, while the AI-turn byte is 1 and the update hold is 0 (`proxy/src/proxy_pacing.h` 1-31) `[C]`. It changes the wall time between two AI Updates, never the human's turn | none: the DLL's one `getSecsPerTurn` call (F3) gets the EXE's 0.1 by the call-site rule `[C]` |
| `[Extras] EnableBugfixes` | 1 | **as `FixHitlessCityStrike`** (needs a live run) | No reader of its own: each fix asks `Vp64Opt::Extra` (`live-options.md` 2.3 `[C by that file]`). Of its ten members only `FixHitlessCityStrike` is not picture only (`options/src/vp64_options.cpp`, the `kCatBugfix` rows and their `kMp` fields `[C]`) | as its members |
| `[Extras] EnableVisualAdditions` | 0 | **as its three timing members** (needs a live run) | As above; of its members only `QuickCombatAnimations`, `AirAnimationMaxSeconds` and `ExperimentBriefMovement` are not picture only `[C, same table]`. Release value 0, so all three are inert in the release | as its members |
| `[Extras] FixHitlessCityStrike` | 1 | **needs a live run** | The server's fight clock lands the Mobile SAM's city strike (AnimRunner `setHitlessCityStrike`, `server/src/units/srv_units_scene.h` 198-200) `[C]`; read only while route S plays the fights. The fight's record is let go about 2 s after the start instead of 12 s | none (F1) |
| `[Extras] QuickCombatAnimations` | 0 | **needs a live run** | The server's fight clock runs the strikes after the first at 3x (`srv_units_scene.h` 225-229) `[C]`; only with route S | none (F1) |
| `[Extras] AirAnimationMaxSeconds` | 0 | **needs a live run** | The server ends an air fight after at most N seconds (`FightClock::setAirCap`, `srv_units_scene.h` 230-232) `[C]`; only with route S | none (F1) |
| `[Extras] ExperimentBriefMovement` | 0 | **needs a live run** | The proxy caps the DLL's answer to the EXE's `ICvUnitInfo1::GetMoveRate` to 0.5 s (`proxy/src/proxy_brief_movement.h`) `[C]`. Nothing in the DLL calls `GetMoveRate`: its only uses are the export (`CvDllUnitInfo.cpp` 94-96) and its definition (`CvUnitClasses.cpp` 2032) `[C]`. The walk's hold of queue B is shorter (F4), and so is the local end-of-turn wait (F8) | none |

Result: **no key of the ten must match by the code.** One is picture only outright (`ServerRenderer`, which in a played
game is 1 on every patch machine anyway). Nine need a live run; their only path to the game is the EXE's Update cadence
in the AI turns and the local end-of-turn wait, which is picture only if P holds, so the expected live result is "picture
only" for all nine `[I]`.

`docs/OPTIONS.md` ("When a change takes effect", the network game column) is not changed by this part; its "unknown"
advice (keep the same value) stays until the live part.

## 4. For 5436's field 4 (a finding, not an edit of 5436's files)

- **From the ten, field 4 needs no key today** `[C, with P open]`. A key of the ten joins field 4 only if its live arm
  (section 5) shows a difference and the lead chooses the host's value for it instead of the stock value.
- The keys that `docs/OPTIONS.md` marks "must match" today are not judged here: `HiddenEmbarks`, `AiSkipVisualDrain`,
  `AiDrainUnordered`, `GameEventsOneCrossing`, `PlotYieldsOneCrossing`, `LeanLuaCrossing`, `EnableGameplayChanges`,
  `DeferAIDiplomacy`. Until their own `[L]` runs, they are field 4's list.
- Observation for the live part `[C by proxy/src/proxy_pacing.h, header]`: `AiSkipVisualDrain` (option 2, a write of the
  EXE's GameViewState field +0x8CC) and `AiDrainUnordered` (option 4, queue B's ordering byte) act on the same frame gate
  as `AiUpdateTickMs` and write nothing in the DLL. They act only while Quick Combat and Quick Movement are both on (D246),
  so their live arm needs the opposite game options to the nine below. `DeferAIDiplomacy` changes nothing in a network
  game by its own rule (`idea-0458-third-extras-category.md` 5, rule 2: `IsDeferred()`); a field 4 entry for it is
  harmless.

## 5. What the live part needs (waits for R1 L1-L4 and an MC TB_GRANT on oldpc and the laptop)

1. **A per-side option in run_pair** (tools/mp, not this ticket's touch). Each side's install writes the release's
   `VP64Options.ini`, and nothing sets one key on one side (`tools/mp/pair/flow.py` `install` 747-790 `[C]`). Needed: an
   argument that writes given `Section.Key = value` lines into this side's file after the installer, backed up by hash and
   restored, named in `pair.json`, and not counted as a product difference by `twomachine.py`.
2. **Game options so that the keys have something to act on.** Quick Combat **off** and Quick Movement **off** (host's
   setup, shared by the game), else nothing is animated and none of the nine acts (`combat-choreography.md` 1, point 6).
   Fights and walks that the humans can see during the AI turns, for example Raging Barbarians on a Duel or Tiny map,
   20 or more turns with `--script sanity`. run_pair has no game-option argument today (`run_pair.py` header `[C]`); the
   multiplayer defaults file that `pair/mapsize.py` writes is the place `[I]`. Turn mode: the default (simultaneous) first;
   hybrid turns, where humans and AI players alternate, as a second arm if the lead wants it.
3. **Oracles:** all, with `mp_turn_digest = 2` on both sides (the dump names the variable) and `savediff` at the last
   turn.
4. **Arms.** Host oldpc (player 0), joiner laptop (player 1), as in `mp-oracles.md` 2.9.
   - **L-A, fast host, stock joiner.** Host: the release's file plus `EnableVisualAdditions = 1`,
     `QuickCombatAnimations = 1`, `AirAnimationMaxSeconds = 3`, `ExperimentBriefMovement = 1` (with the release's
     `AiUpdateTickMs = 0`, `ServerUnits = 1`, `ServerCombat = 1`, `EnableBugfixes = 1`, `FixHitlessCityStrike = 1`).
     Joiner: `AiUpdateTickMs = -1`, `ServerUnits = 0` (so no route S: the EXE plays its fights), `EnableBugfixes = 0`,
     `EnableVisualAdditions = 0`. Every one of the nine differs between the machines. The release's
     `AiSkipVisualDrain = 1` and `AiDrainUnordered = 1` (D375) stay equal on both and are inert here, since they act only
     with Quick Combat and Quick Movement on (D246).
   - **L-B, the same with the sides swapped.** The host is the machine that sends the AI players' sync checks
     (`FSerialization::SyncUnits`, CvUnit.cpp 78-95 `[C]`), so the two directions are not the same test.
   - **Proof that each mechanism acted**, per side, else the arm is "not exercised", never "equal": route S's armed and
     engaged line and fights held by route S in the AI turns, from the hold's log lines (fast side > 0; the exact line
     to count is the live worker's to name); `render host: quick combat V2: ... in
     effect`; `render host: air fight cap 3 s: ... in effect`; `brief movement: on, calls C, capped K` with K > 0; the
     `pacing:` lines of `AiUpdateTickMs` on both sides.
   - **Verdict.** Equal digests at every turn and savediff equal in both arms: the nine are picture only `[L]` (the
     acceptance's "flipped on one machine only", here all at once). A difference: digestcmp names the first turn, kind
     and variable; then one arm per key, in the order `AiUpdateTickMs`, `ServerCombat`, `ExperimentBriefMovement`,
     `QuickCombatAnimations`, `AirAnimationMaxSeconds`, `FixHitlessCityStrike`, until the key is found. If the lead wants
     one arm per key from the start, that is nine arms each way instead of two.
5. **For a key that must match after all**, the stock value in network games is the cheap form where it exists:
   `EndTurnQuickTick` already asks the DLL's pregame for a network or hot-seat game and stays off there
   (`proxy/src/proxy_pacing.cpp` `GlueMultiplayer` 2497-2516 `[C]`); `AiUpdateTickMs` could do the same. Otherwise the
   host's value through T6a's field 4 (rule 1 of `idea-0458-third-extras-category.md` 5).
6. Estimate `[I]`: two arms of about 60 to 90 minutes each on the testbed pair, plus the run_pair change (about 2 hours).

## 6. Not verified

- P (section 2) is inferred: no network game has been run with any of the ten different between the machines.
- That the EXE calls `UnitIsMoving` during a walk (F8): the call site is known only as one call instruction
  (`tools/ifcat/evidence/5302/call-sites.tsv` 600, `[I]` there).
- The other 62 options (72 in the table, `live-options.md` 2.1) keep 5667's sorting; this part did not re-check them. Whether any of those "picture only" extras
  also changes how long a fight or walk holds the queue was not traced.
- Hot seat and play-by-e-mail are not network games here; they were not looked at.
