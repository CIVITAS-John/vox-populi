# Interfaces and traffic

What crosses between the EXE and the DLL, and how often, in a live late game.

## 1. The boundary's shape

Three directions, two threads.

| Direction | Surface (2026-11-09 study) | Nature |
|---|---|---|
| Engine -> DLL (ICv* interfaces, implemented by the DLL's `CvDll*` wrapper classes) | 55 interfaces, 1,106 methods (all 1,106 instrumented) | Synchronous; mostly wrapper lifetime and tiny getters |
| UI Lua -> DLL (Lua libraries the DLL registers) | 3,481 methods | Synchronous reads; a script cannot proceed without the answer |
| DLL -> engine (`gDLL` = `ICvEngineUtility*`, `DLLUI` = `ICvUserInterface*`, script system) | 164 distinct methods used, 421 covered by generated forwarding proxies | Mostly fire-and-forget notifications, lock plumbing, a few selection getters and Lua hook results |

Model count at the pin `d351d20b3` (2026-12-02, `[C]`, `proxy/model/interfaces.json` and `policy-table.tsv`): **63
EXE-to-DLL interfaces with 999 own virtuals**; 12 DLL-to-EXE interfaces with 616, of which the DLL calls **310** (306
marked `unused`; the 9007 audit at its own pin lists 285, `tools/drift/evidence/9007/engine-calls.tsv`). The 2026-11-09
"55 interfaces" are the lines with `GUID guid` in `CvDllInterfaces.h`, not an interface count, and its "1,106 methods"
are the wrappers' methods counting inherited ones per wrapper (`proxy-design.md` section 2). (Added 2026-12-02, ticket
5303; the table above had no pointer to the compiler's count.)

Other counts in the sources (different dates and counting bases; see "Contradictions" at the end):

- 2026-09-03 verdict (superseded in part): **88 ICv* interfaces / 958 virtuals / 4,417 Lua methods**.
- 2026-11-01 unit-test study: `ICvEngineUtility4` has **258 virtuals, 163 used** by the DLL. The contract a host must
  satisfy also includes `ICvUserInterface2`, the script system, a `Database::Connection*`, the three closed Firaxis
  DLLs, and **22 C exports** the DLL looks up in the EXE with `GetProcAddress(GetModuleHandle(NULL))` (5 of them crash
  in `DllMain` if missing: log manager x2, file system, FString init data x2).

Threads (headless `engine-contract.md`, measured in traces of the real game, 2026-10-25 runs):

| Thread | What it does at the boundary |
|---|---|
| Main / UI thread | Boot, front end, new game (map generation, `Init2`), shutdown; in the turn loop: rendering getters, `UpdateTestEndTurn` (human turn), `UnitIsMoving`, `Map::UpdateLayout`, Lua object pushes, net-message delivery (`Response*`), tuner/UI Lua |
| Game-core thread | Only `CvDllGame::Update` at depth 0 (plus wrapper `Destroy`); AI, autosave `Write`s, hooks and `send*` are nested inside it |
| Render workers | Only terrain/feature/plot getters (`GetEffectTypeTag`, `GetFeatureType`, ...) |

The EXE does not fetch the game context once at boot: its context getter calls the DLL's export `DllGetGameContext`
each time it runs and hands the result to its caller (`proxy-design.md` 17.4 and 34.1, build 4390913, `[C]`; added
2026-12-02, ticket 5303, from W3's finding; `load-sequence.md` 6 corrected the same day).

`Update` runs on the core thread **while the UI thread keeps calling the DLL**. The DLL picks its pathfinder instance
and trade-path caches by the answer to `IsGameCoreThread`, so a server must emulate the thread role. Each `Update` is
wrapped in `GetGame`/`Destroy`; the wrapper acquires and releases the game-core lock, which the EXE owns. One `Update`
processes one player; the real game waits a median **~105 ms between Updates** (2.6 s of a ~3 s early turn is idle
pacing).

## 2. The benchmark setup

Measured 2026-11-09 03:00-03:45 with an instrumented release DLL.

| Item | Value |
|---|---|
| Save | `ModdedSaves/single/VP8P-HUGE_0350`: Huge (128x80 = 10,240 plots, Continents), turn 350, Modern era |
| Game state | 8 majors, 28 players alive, 845 units, 124 cities; human Ramesses II (79 units, 13 cities) |
| Mods | CP + VP + (3a) EUI |
| Frame rate | uncapped, ~155 fps |
| Frame proxy | `CvDllGame::GetGameTurn`, called 9.47 times per frame (no Present count available) |
| "Slot" | a fixed 16.67 ms window |
| Machine | i9-13900KS |

## 3. UI Lua -> DLL (UI thread)

| Scenario | secs | fps | calls/s | per frame | per slot median / p95 / p99 / max | distinct methods | pushes/s (new objects) | returns a value |
|---|---|---|---|---|---|---|---|---|
| a idle | 30.4 | 156 | 38 | 0.25 | 0 / 3 / 3 / 393 | 56 | 18.5 (1) | 100% |
| b pan + zoom | 30.4 | 154 | 910 | 5.9 | 0 / 16 / 613 / 619 | 177 | 21.7 (143) | 100% |
| c city view (Thebes, pop 35) | 15.3 | 155 | 80 | 0.5 | 0 / 3 / 3 / 651 | 61 | 38.2 (5) | 100% |
| d tech tree | 15.4 | 141 | 0 | 0 | 0 / 0 / 0 / 0 | 0 | 0 | - |
| e1 tooltips (top panel, map, units) | 20.4 | 156 | 172 | 1.1 | 0 / 3 / 28 / 656 | 290 | 27.6 (18) | 98% |
| e2 diplomacy overview | 15.3 | 156 | 43 | 0.3 | 0 / 3 / 3 / 305 | 52 | 23.4 (1) | 100% |
| e3 economic overview | 15.3 | 155 | 0 | 0 | 0 | 0 | 0 | - |
| f1 AI turn 350->351 | 127.1 | ~5 | 9,519 (1.21 M per turn) | - | 0 / 31 / 4,303 / 53,062 | 408 | 649 (2,525) | 99.7% |
| f2 AI turn 351->352 | 58.3 | ~10 | 18,377 (1.07 M per turn) | - | 0 / 2,000 / 6,425 / 30,659 | 383 | 1,455 (2,398) | 99.6% |

"Returns a value" = the C function returned at least one result, counted in the thunk.

Screen-open bursts (each screen above was measured from 4 s after it opened; this table is the opening itself):

| Transition | Lua calls | Busiest slot |
|---|---|---|
| open city view | 26.8k | 3.4k |
| close city view + open tech tree | 35.1k | 7.3k |
| open diplomacy overview | 23.8k | 14.1k |
| open economic overview | 6.5k | 3.2k |

Steady state is 0.3-6 calls per frame; bursts of ~600 calls in one slot every few seconds.

Top methods:

- Idle: `Map.GetPlot` 553, `Plot.CalculateYield`, `Plot.GetYieldWithBuild`, `Plot.GetBuildTime`, `TeamTech.HasTech`, `Plot.CanBuild`.
- Pan/zoom: `Unit.IsHasPromotion` 17,179, `Plot.GetBestDefender`, `Unit.IsEmbarked`, `Unit.GetDomainType`, `Plot.GetX`/`GetY`, `Map.GetPlot`, `Unit.GetBaseCombatStrength`, `Plot.IsHills`, `Unit.CanEverRangeStrikeAt`.
- AI turn f2: `Unit.IsHasPromotion` 303,770; `Player.IsMinorCivDisplayedQuestForPlayer` 93,100; `City.IsHasBuilding` 69,375; `Game.GetCorporationFounder` 40,288; `Map.GetPlot` 27,222; `Plot.GetPlotCity` 26,870; `City.GetOwner` 25,403; `City.IsFranchised` 15,282; `Game.CanHandleAction` 15,204; `Player.IsMinorCiv` 12,128; `Deal.IsPossibleToTradeItem` 11,531; `Game.GetResourceUsageType` 11,340.
- Across both AI turns `Unit.IsHasPromotion` is 300-440k per turn.

Instance pushes per AI turn: Plot 37k, City 32k, Unit 11k, League 5k; only ~2.4k created new handle objects. Lua
running on the core thread (GameEvents listeners) made 1.4-5.3k calls per turn.

Not counted: GameInfo, Locale, UI, Events and ContextPtr live in the EXE and never cross; `ICvEngineScriptSystemArgs1::Push*`
calls; Lua-channel calls on the core thread. Only DLL-registered Lua functions (the `Method`/`RegisterMethod` tables and
the Cities/Units/Areas iterators) were counted.

## 4. Engine -> DLL (CvDll* wrappers)

Classes: **lifetime** = `Destroy`, `QueryInterface`; **static handle** = a wrapper the client could compute itself
(`GetGame`, `GetPreGame`, `GetPlayer`, `Map::GetPlot`, `Get*Info`); **lookup** = returns an object after a real lookup
(`GetUnit`, `GetPlotCity`); **getter / command** = returns a value / returns void.

UI thread, per frame:

| Scenario | calls/s | per frame | lifetime | static handle | getter | lookup + command | per slot median / p99 / max |
|---|---|---|---|---|---|---|---|
| idle | 150,878 | 968 | 531 | 233 | 202 | 2 | 2,586 / 10.6k / 11.4k |
| pan/zoom | 246,921 | 1,607 | 706 | 348 | 549 | 2 | 2,586 / 21.9k / 44.3k |
| city view | 146,390 | 943 | 523 | 228 | 192 | 0 | 2,544 / 9.4k / - |
| tech tree | 137,821 | 980 | 535 | 236 | 209 | 1 | 1,826 / 12.9k / - |

Top idle calls per frame:

| Class | Calls per frame |
|---|---|
| lifetime | `CvDllGameContext::Destroy` 157, `CvDllPlayer::Destroy` 142, `CvDllGame::Destroy` 87, `CvDllPlayer::QueryInterface` 70 |
| static handles | `GetGame` 87, `GetPlayer` 72, `GetPreGame` 64 |
| getters | `IsHuman` 69, `slotStatus` 63, `GetGameTurn` 9.5, `HasTurnTimerExpired` 6.4, `GetActivePlayer` 5.2, ~5 each for plot/terrain getters |

Panning adds ~60 terrain getters per frame. Render worker threads made only 214 calls in 30 s.

Core thread, per AI turn (f1 / f2): ~169k / 174k calls; lifetime 67k / 70k, static handles 34k / 36k, getters
58k / 59k, lookups 5k, commands 4.9k / 4.6k. These are engine callbacks made while the DLL is running, e.g.
`CvDllUnit::GetOwner`/`GetID` ~12k each, `Plot::GetPlotIndex` 7k.

## 5. The 63-player-slot poll and the game-core lock

- The EXE walks **all 63 player slots every frame** through wrapper objects: `GetGame`/`GetPreGame`/`GetPlayer`,
  `QueryInterface`, `IsHuman`/`slotStatus`, `Destroy`. REPORT.md: **about 830 of the 968** inbound calls per idle frame.
- Each `CvDllGame` and `CvDllPlayer` wrapper (only these two; corrected 2026-11-10) takes the game-core lock through an
  outbound `GetGameCoreLock`/`ReleaseGameCoreLock` pair: **317 DLL -> engine calls per frame** on the UI thread outside
  AI turns, all lock calls except ~1 per frame of `IsSPAutoEndTurnEnabled` - that is **~158 pairs** (86.5 `GetGame` +
  72 `GetPlayer` constructions per frame), not 317 pairs. Most of them are **recursive re-entries** by a thread that
  already holds the lock; only about **2 per frame** in the slot poll are first-level acquisitions that can wait
  (correction below).
- During an AI turn the core thread holds the lock and the UI falls to **5-10 fps** (2026-11-09 benchmark).
  **Corrected 2026-11-10 (measured live, section 9.1):** the UI's first-level lock waits in an AI turn total about
  0.1 s in 205 s (p99 0.10 ms per frame); the low fps comes from leader screens and UI work, not from lock waits.
  (Replaced: "the UI thread's first-level acquisitions wait on it ... not yet measured".)
- **Correction 2026-11-10 (epic 1300, task 1304; decompile of the DX11 EXE, [C]):** the 317 lock calls per frame are
  mostly **re-entries, not waits**. Only `CvDllGame` and `CvDllPlayer` lock, in their constructors
  (`CvDllGame.cpp:21-33`, `CvDllPlayer.cpp:21-33`, Release-5.4.8); `CvDllPreGame` and `CvDllGameContext` never do. The
  poll is `FUN_006A1DC0`: it creates the active player's `CvDllPlayer` wrapper before the 64-slot loop, keeps it alive
  through the loop and calls `HasTurnTimerExpired` on it every frame, so every per-slot `GetGame`/`GetPlayer`
  acquisition is a recursive re-entry by the lock owner. Under contention the poll waits about **twice per frame**
  (the `GetActivePlayer` wrapper and the active-player wrapper), not 128 times. Per-frame counts match the idle CSV
  (slotStatus 62.5, GetPreGame 63.5, QueryInterface 70, IsHuman 69). `CvGame::hasTurnTimerExpired` (`CvGame.cpp:2062`)
  is not read-only when `GAMEOPTION_END_TURN_TIMER_ENABLED` is on (resets the timer, walks all units), so it needs the
  lock. During an AI turn the UI thread also takes the lock per frame for `CvDllPlayer::GetUnit` (35/frame),
  `IsEverAlive` 21, `IsTurnActive` 14, `GetGameTurn` 9.5 and others [L, f2 CSV]; how many of all these are top-level
  (waiting) acquisitions was not recorded, so which calls actually stall the UI is **not known**. Detail and the
  decompile recipe: `tracker/issues/1304-i0-slot-poll-lock.md` Findings 1-10. (Replaced: "each wrapper takes the lock"
  read as 317 waits per frame.)
- Overall, 55% of inbound calls are `Destroy`/`QueryInterface` and 24% static handles.
- What the client needs instead (REPORT.md bottleneck 1): a mirror of `slotStatus`/`IsHuman`/`GetGameTurn`/
  `HasTurnTimerExpired`/`IsPaused` that the server pushes when something changes.

## 6. DLL -> engine (gDLL, DLLUI, script system)

Per AI turn:

| Class | f1 core | f2 core | f1 main | f2 main |
|---|---|---|---|---|
| plumbing: `IsGameCoreThread`, `Has`/`Get`/`ReleaseGameCoreLock`, `GetScriptSystem` | 1,164,917 | 1,063,792 | 516,764 | 353,806 |
| script: `CreateArgs`/`DestroyArgs`/`CallTestAll`/`CallHook`... | 113,271 | 91,986 | 768 | 21 |
| notifications (void) | 25,175 | 36,775 | 435 | 51 |
| getters whose return value the DLL uses | 16,576 | 20,241 | 50,248 | 45,616 |

Top core-thread calls, f2:

| Kind | Calls |
|---|---|
| plumbing | `IsGameCoreThread` 647,881; `HasGameCoreLock` 220,528; `GetScriptSystem` 97,199 |
| script system | `CreateArgs`/`DestroyArgs` 30,662 each; `CallTestAll` 28,379 |
| notifications | `setDirty` 23,727; `SetSpecificCityInfoDirty` 3,859; `GameplayUnitShouldDimFlag` 2,923; `GameplayUnitTeleported` 1,576; `GameplayFOWChanged` 1,369 |

Outbound calls whose return value the DLL uses: selection reads (`isCitySelected` 7.6k, `IsUnitSelected` 4.9k,
`getSelectionPlot` 4.7k, `GetHeadSelectedUnit`), `GetAdvisor*AttackInterrupt` 1.3k each, every
`CallTestAll`/`CallHook`/`CallAccumulator` (the hook result) and `CreateArgs`, and all the plumbing calls.

Lock and thread-check plumbing is **77%** of the core thread's crossings (`IsGameCoreThread` ~670k, `HasGameCoreLock`
~230k); about 1.1 M per turn; it would be server-local. Script hooks: **30-38k calls per turn return a value**
(projection.txt "script returning calls": 37,693 in f1, 30,662 in f2); GameEvents listeners live in the UI's Lua state.

As built (2026-12-02, `[C]`): the lock and thread-role plumbing is server-local in remote mode, but the script system
(`ICvEngineScriptSystem1`, `ICvEngineScriptSystemArgs1`) **crosses** to the EXE (`proxy-design.md` 11.2;
`server/src/remote/srv_remote_objects.cpp`), although the model's `policy-table.tsv` classes its 24 methods
`server_local` (that column is the plan's class, not what the build does). (Corrected 2026-12-02, ticket 5303; the
section read as if the script system stayed in the server.)

## 7. Nested re-entrant calls

- `Game.CanHandleAction` (Lua -> DLL) calls `shiftKey`, `isCitySelection` and `GetHeadSelectedUnit` (DLL -> engine)
  about **15k times per turn** on the UI thread.
- The engine calls `GetOwner`/`GetID`/`GetPlotIndex` back into the DLL from inside notifications, **about 60k per turn**.
- Headless traces list further callbacks nested in outbound calls: `CvDllMap::UpdateDeferredFog()` inside
  `GameplayUnit*`/`GameplayCityCreated` notifications (4,999 in a 100-turn A/A run), `CvDllUnit::SetupGraphical()`
  inside `GameplayEraChanged`, the whole `Write` sequence inside `AutoSave`, `RegisterScriptLibraries(L)` inside
  `CreateLuaThread("VP_LUAAPI")`, `CvDllPreGame::autorun()` inside `GetAutorun`.
- REPORT.md: they "complicate the protocol more than they cost in time". The study: each side must service incoming
  requests while waiting for its own answer, and every bug there is a deadlock or a stale read.

## 8. AI-turn wall time and leader screens

| Turn | Wall | Stalled on AI leader screens | Core thread busy | `Update` calls |
|---|---|---|---|---|
| f1 350->351 | 127.12 s | 89.1 s | 25.15 s | 39 |
| f2 351->352 | 58.3 s | 19.9 s | 26.81 s | 36 |

Screens: a peace offer, a missionary demand, a denouncement, answered by hand (Refuse, Very well, Back). Why the
turn stops [C, source at `Release-5.5`, one-off 9086, 2026-11-25]: in single player an AI that opens a leader screen
sets `SetWaitingForBlockingInput` and the rest of its turn (`doTurnPostDiplomacy`: economy, military, cities) waits
for the answer; the deferral Extra that removes the wait is specified in
`research/07-architecture-decisions/deferred-ai-deals-spec.md` (tickets 0786-0787). Almost
nothing crossed the boundary while they were up. Per AI turn the core thread crosses the boundary **1.4-1.5 M times**
against 25-27 s of compute; what really has to cross is 25-37k fire-and-forget notifications plus 80-118k synchronous
calls (0.02 s per turn with spinning, 1.1-1.5 s with events).

## 9. Cheap EXE-side finds

1. **Slot-poll lock.** The per-frame slot poll takes the game-core lock through every `CvDllGame`/`CvDllPlayer` wrapper
   constructor (`CvDllGame.cpp:21-33`, `CvDllPlayer.cpp:21-33`), but nearly all of those are re-entries; it is **not
   established** that the poll is why the UI drops to 5-10 fps during AI turns (corrected 2026-11-10; the 2026-11-09
   statement read "which is why the UI drops to 5-10 fps"). Candidate DLL-side fix: skip the lock for pregame-only reads in the wrapper
   constructors. Needs a safety check before shipping; the study says the pattern fits "the EXE-interop framework
   already in review". REVIEW.md puts it in increment 0 (in place, shippable now). In the out-of-process design the
   contention disappears structurally because the proxy answers slot polls from a local mirror.
   **2026-11-10 (epic 1300, [C]):** skipping the lock in the slot poll alone removes about 2 lock waits per frame, not
   317, and the "pregame-only reads" do not cover the poll: it also calls `HasTurnTimerExpired`, which mutates state
   when the end-turn timer option is on (section 5 correction). A lock-free poll is possible in single-player (an
   option-off fast path plus a whitelist of `GetActivePlayer`/`GetPlayer`/`QueryInterface`/`IsHuman`), but the
   whitelist applies at every EXE call site (~174 callers of the GetGame helper `0x42C640`, not audited) and moves the
   acquisition later (lock-order risk). Expected fps gain during AI turns is small and unmeasured; the next step is to
   measure top-level lock waits per EXE call site in a live run (tracker 1304, options A-E). **Decision D17
   (MC, 2026-11-10): option A**, no lock change ships from epic 1300; a diagnostic build on throwaway fork branch
   `diag/ui-lock-waits` measures UI-thread first-level waits and core-thread hold durations in the live huge-save run
   (task 1305); the measured profile and a recommendation among B (lock-free poll), C (wider whitelist), D (more
   core-thread yields), E (server mirror) are added here, and any fix becomes its own epic.
   The diagnostic exists (2026-11-10, task 1304): fork branch `diag/ui-lock-waits` @ 070d476ed (throwaway), DLL SHA-256
   `BF9E7FB5...EB0F8D` in `<pins_dir>\dlls\diag-uilockwaits-070d476e\`; opt-in `crashlogs\uilockwaits.enabled`
   or `VP_UILOCKWAITS=1`; six `uilockwaits_*.csv` in the cache folder; off and on both play identically to base over
   200 headless turns. Headless only (no UI thread there) [I]: 77% of the core thread's lock-held time is in spans of
   16 ms or more (longest 1.17 s); a UI acquisition at a random moment would wait ~35 ms for the next release, and two
   such waits per frame give ~14 fps, in the range of the observed 5-10 fps. To be confirmed live (task 1305).
   **Measured live 2026-11-10 (task 1305 R2) [L]: the UI thread does not wait on the game-core lock in any
   meaningful amount; the headless inference above is superseded.** Setup: Test instance c5h-b, copy of
   VP8P-HUGE_0350 (Huge, t350), DLL `cecf5495...` (instance-aware-instruments 440878983 + diag/ui-lock-waits),
   marker on, census off, harness cloaked; analyzer `1304-uilockwaits/analyze_uilockwaits.py` (team notes folder),
   output `<pins_dir>\evidence\1305\live\R2\analysis-*.txt`.

   | phase | wall | UI frames (slot polls) | fps | frame p50 / p99 ms | UI lock wait total | core held |
   |---|---|---|---|---|---|---|
   | idle human turn | 60 s | 11,549 | 192 | 5.2 / 7.9 | 0.0 s | 0.1 s |
   | pan (posted arrow keys) | 30 s | 5,025 | 165 | 6.0 / 10.8 | 0.0 s | 0.0 s |
   | city screen | 34 s | 5,209 | 154 | 6.5 / 9.4 | 0.0 s | 0.1 s |
   | AI turn 350->351 incl. ~3 min of leader screens | 205 s | 1,665 | 8.1 | 6.6 / 122 | **0.1 s** | 17.4 s |
   | idle after the AI turn | 30 s | 3,261 | 109 | 10.0 / 12.4 | 0.0 s | 0.0 s |

   - In the AI turn only 2 UI waits were >= 1 ms: 91.2 ms (the core let go in the `PlayerCanEverResearch` Lua hook)
     and 4.7 ms (`CityEventCanTake`), both at EXE call site 0x0040C165 (the GetGame+GetPlayer helper; callers
     0x0069E31A, 0x0045307C). 10 more waits of 53-202 us, mostly when the core did not hold the lock at all.
   - Core-thread holds in the AI turn: 38,156 spans, 17.4 s of 205 s; longest 2.92 s inside the `PlayerCanTrain` Lua
     hook; spans >= 1 ms dominated by Lua hooks (`CanStartMission` 4.4 s in 251 spans, `PlayerCanTrain` 3.5 s,
     `CanDeclareWar` 1.5 s, `UnitSetXY` 1.2 s) and tactical pauses.
   - The low average fps in an AI turn is the leader screens (the slot poll does not run while one is up; one frame
     lasted 90.9 s) and UI work, not lock waits (p99 lock wait per frame 0.10 ms).
   - **Recommendation (D17 deliverable):** do not pursue B (lock-free poll) or C (wider whitelist): they would save
     about 0.1 s per AI turn here. D (more core-thread yields) has no target while the UI is not waiting. E (the
     server's local mirror) stays the structural answer. Caveats: one AI turn on one save; the 2026-11-09
     benchmark's 5-10 fps counted leader-screen time and ran with per-call counters on every crossing.
2. **~105 ms pacing.** Headless traces show the real game waits ~105 ms (median) between `Update` calls; 2.6 s of a
   ~3 s early turn is idle pacing. The sources flag it but propose no fix.

## 10. The instrumentation

| Piece | What it did |
|---|---|
| `CvGameCoreDLL_Expansion2/BoundaryCounters.{h,cpp}` | Per-call counters: a thread-id read, two interlocked increments and a QPC read per counted call (~30-50 ns, **estimated, not measured**: ~0.05 ms per frame, ~0.2 s per AI turn) |
| `Boundary::HitIn(n)` in all 51 `CvDll*.cpp` | Engine -> DLL counts; method names in `BoundaryInNames.gen.h` |
| `BoundaryProxies.gen.h` | Generated forwarding proxies over 421 DLL -> engine methods |
| Thunks in `Lua/CvLua{Area,City,Deal,League,Player,Plot,Team,TeamTech,Unit,Game,Map}.cpp` and `Lua/CvLuaScopedInstance.h` | Lua -> DLL counts, pushes, "returns a value" |
| `BoundaryLuaChannel.cpp` | Ported Lua channel used to drive the live game |
| Hook-ups in `CvDllContext.cpp`, `CvGame.cpp`, `CvDllDatabaseUtility.cpp`, `CvGameCoreDLLPCH.h`; `build_vp_clang.py` | Wiring and build |
| `gen/gen_out_proxies.py`, `gen/insert_inbound.py` | Generators for the proxies and the inbound insertions |

Location: **uncommitted on branch `boundary-benchmark`** of the Community-Patch-DLL checkout, cut from
`instant-yield-triggers` plus the `engine-queue-guard` commits 2f954ff99 and ac7afabc2 (`CvGlobals.cpp` conflict
resolved). Data and tools: `experiments/boundary-benchmark/` in that checkout (`results/results.json`,
`results/methods_<scenario>.csv`, `results/projection.txt`, `run2_data/timeline.csv`, `ipc/`, `shots/`, `tools/`, `gen/`).
The generated proxies and name tables are a natural starting point for package C's "generated interface proxies"
(inference, not stated in the sources).

Caveats (REPORT.md): one save, one machine; no Standard/Large comparison (`Catherine_0062` hit
`Building_ThemingBonuses.ConsecutiveEras`, missing from the installed 5.4.8 DB; the Oda saves need the League Project
Alerts mod); the first run was discarded (the Lua channel created its thread before `GameInfoTypes` was filled); pan/zoom
was synthetic input; the end-turn script dismissed blocking notifications and zeroed unit moves; the original DLL was
restored afterwards (sha256 262aee88c5312c4b...).

## 11. Which EXE-to-DLL methods the stored counters saw (ticket 5301, epic 5300 W0, 2026-12-02)

The first answer to "which interface methods does the EXE call", from call counters the project already stored. Table,
script and numbers: `tools/ifcat/evidence/5301/` (`seen.tsv` one row per method, `via.tsv` one row per inherited
method and holder, `per-interface.tsv`, `gaps.tsv`, `runs.tsv`, `meta.json`, `summary.md`; data schema `ifcat-1`,
`tools/ifcat/schema.md` of ticket 5304). Measured 2026-12-02 02:40-02:55 EST on the model of the DLL pin `d351d20b3`
(`proxy/model/interfaces.json`, generated 2026-12-01). Counted per method: the method's declaring interface, name and
x86 slot (overloads separate); `QueryInterface` and `Destroy` are the two `ICvUnknown` rows whatever interface the
EXE held, and the holder is in `via.tsv`.

Regenerate:

```
python -I tools/ifcat/stored/stored_counters.py                          # repository runs only
python -I tools/ifcat/stored/stored_counters.py --local-list <file>      # plus local runs (one path per line)
```

The local list of 2026-12-02 was made with `find /c/c5-64bit-work /f -maxdepth 8 -name vpproxy-calls.tsv -o -name
proxy-calls.tsv` (7,187 files; about 20 min for both drives). It stays local; committed files hold only `local:<drive>/<path>`
ids.

### 11.1 The two counter files `[C, proxy/src/proxy_rt.cpp WriteStats and proxy/gen/gen_runtime.py, read 2026-12-02]`

| File | Written by | Rows | Holder of inherited methods |
|---|---|---|---|
| `proxy-calls.tsv` | the server, totals at the end of the run (`proxy-design.md` 11.9) | per method id (`(kind << 16) + index`), key, direction `engine->dll` or `dll->engine`, calls: only calls that crossed | the kind half of the id |
| `vpproxy-calls.tsv` | the proxy, once, at shutdown, beside `vpproxy.log` | per method key, direction `out` (crossed), `local` (answered by the proxy; since issue 2700), `in` (DLL-to-EXE served) | not recoverable: the key names the declaring interface only |

- **The proxy's shutdown totals are per method, but they are in `vpproxy-calls.tsv`, not in the log.** The log gets one
  aggregate `totals:` line, one `failed calls of <method>` line per method with failures, and `counters written to
  <path>`. 48 of the 144 tracked `vpproxy.log` files have that line; only 9 of them have the `.tsv` committed beside
  them. `[C, counted 2026-12-02]` (Corrects the Architect's brief section 12 point 2, "totals in the log".)
- **They are not complete.** `local` counts only answers that call `NoteLocal`: canonical handles, a `Destroy` of a
  local wrapper, the epoch mirror, the plot block and `HasTurnTimerExpired`. Uncounted on both sides: a
  `QueryInterface` for a GUID of the wrapper's own chain (answered by the generated proxy, never crosses, never
  counted), a `Destroy` of the pinned context singleton, and a `Destroy` that is not the wrapper's last reference.
  So `QueryInterface` is seen (through 4 holders) but its counts are a small fraction of the real ones; the 2026-11-09
  counting DLL saw about 70 `CvDllPlayer::QueryInterface` per idle frame (section 4). A file is written only by a clean
  shutdown (`WriteStats`); a killed or crashed run leaves none. `[C, code read; the uncounted paths not measured]`
- **No repository proxy file holds a `local` row**: all 9 predate issue 2700, and 6 of them are headless-host runs
  (below). Of the 511 counted local runs, 140 have `local` rows; no method was seen only as a local answer: every method
  the proxy answered locally also crossed in some run. `[C, 2026-12-02]`

### 11.2 Which runs are evidence of the EXE

The repository holds **71 `proxy-calls.tsv`** (66 under `server/evidence` and `perf/evidence`, 5 under
`shell/evidence`: 0316, 0329 twice, 0344 twice) and **9 `vpproxy-calls.tsv`**, in 72 run folders `[C, git ls-files
2026-12-02]`; the Architect's 71 is right, the lead's 66 left out `shell/evidence`. **6 of the 72 runs were hosted by
the 32-bit headless tool (`civ5headless.exe`), not the EXE**: `server/evidence/2300/{huge360,kill20,load50b,save10,
t50c}` and `server/evidence/9008/t50` (`proxy-design.md` section 12; their `summary.json` names the tool) `[C]`. The
tool emulates the EXE's calls; its counts are not evidence of what the EXE calls. The script reads the host from the
files beside the counters (`civ5headless` -> headless; `CivilizationV` or an `exe` entry -> EXE) and counts only EXE
runs; headless runs appear in the column `seen_headless_host`.

Local run folders (`C:/c5-64bit-work`, `F:`, 2026-12-02): 7,187 counter files, of which 5,941 are byte-equal copies
(worktree copies of repository evidence) and are skipped; of the remaining 1,016 runs, 511 count (the EXE as host and a
build named by the proxy's or server's `build: repo <commit> dirty=<n> dll_pin <commit>` line: EXE build 4390913 in
288, 26577625 in 162, not logged in 61), 35 are headless-host runs and 470 have no host marker (test suites' scratch
folders: offline harness, `proxy_rt` tests) and are not counted. Local runs feed only the `*_local` columns. `[C]`

### 11.3 The numbers `[C, 2026-12-02]`

| | Methods (999, overloads separate) | Pairs (981, overloads once) |
|---|---|---|
| Seen in 66 repository runs of the EXE | **479** | **478** |
| The same with the 6 headless-host runs (the Architect's base) | 537 | **536** (= the Architect's count exactly) |
| Seen in repository or 511 local EXE runs | **660** | 656 |
| Not seen anywhere | 339 | |

- **The Architect's 536 of 981 is reproduced exactly, but 58 of its methods were seen only by the headless host**
  (`ICvGameContext1` 28, `ICvPreGame1` 22, `ICvGame1` 4, `ICvRandom1` 2, `ICvCivilizationInfo1` 1, `ICvNetInitInfo1`
  1); 39 of the 58 are seen in local EXE runs. The difference is not overloads (one pair has two seen overloads) and
  not the proxy side (no repository proxy file adds a method). (Corrects the brief's section 3 "536 of 981".)
- Interfaces with no own method seen in repository runs: 14, the Architect's 13 plus `ICvNetInitInfo1` (headless
  only). With local runs: 5 (`ICvGameContext3`, `ICvGameOptionInfo1`, `ICvPlayer3`, `ICvPromotionInfo1`,
  `ICvVictoryInfo1`); `ICvGameContext3` and `ICvPlayer3` are held (inherited methods are called through them: the EXE
  holds the most derived version), their one own method is not seen.
- Interfaces the EXE was seen holding (any crossed call through them, from the server's method ids): 42 of 63 in
  repository runs, 50 with local runs. `Destroy` crossed through 41 (49) of its 63 holders, `QueryInterface` through 4
  (section 11.1 says why so few).
- Side: 364 methods counted only in server files, 115 in both (the 3 real-EXE runs of issue 2500 with both files), 0
  only in proxy files.
- The busiest: `ICvUnknown::Destroy` 170 M calls of 584 M in the repository runs, `ICvPlayer1::IsHuman` 82 M,
  `ICvPreGame1::slotStatus` 79 M, `GetGame` 59 M, `GetPlayer` 51 M, `GetPreGame` 46 M (the 63-slot poll, section 5).
- Cross-check: all 51 engine-to-DLL names in the 2026-11-09 counting DLL's top-25 lists (section 10) are seen. `[C]`
- Local runs add 181 methods, mostly setup (`ICvPreGame1` 74, from the human-input journeys through the setup
  screens), `ICvGameContext1` 20, `ICvPlayer1` 12, `ICvGame1` 10, `ICvPlot1` 10, net messages 10.

### 11.4 The gap list `[I: the situation is a heuristic by interface and method name]`

`gaps.tsv` lists the 520 methods not seen in repository runs with the `situation_class` most likely to call them and
whether local runs saw them. Not seen in repository runs / of them seen locally: human turn (units, plots, info records,
game flow) 208 / 62; setup and pregame 152 / 85; net messages and multiplayer 77 / 16; WorldBuilder maps 23 / 3;
diplomacy and trade 17 / 0; tuner 10 / 2; combat 7 / 1; replay and end of game 6 / 4; saves 5 / 2; city screen 4 / 2;
new game 4 / 2; other 7 / 2. Not seen anywhere: `ICvPreGame1` 52, `ICvGameContext1` 48, `ICvNetMessageHandler1-3` 47,
`ICvGame1` 22, `ICvWorldBuilderMapLoader1` 20, `ICvPlot1` 15, `ICvGameAsynch1` 12. These steer W1 (static pass) and W2
(live coverage).

### 11.5 What the stored counters do not show

- "Not seen" is "not seen in stored runs", never "not called": the runs are single-player, mostly AI turns, idle and
  short human turns; no multiplayer, hot seat, WorldBuilder, scenario or tuner run is known among them `[I: from the
  run folders' tickets, not checked run by run]`.
- Calls the proxy answers without counting (11.1) are invisible: chain `QueryInterface` counts and holders, non-last
  `Destroy`.
- The thread and the situation of a call are not in the totals (the per-turn file has the turn by interface only).
- `situation` in `seen.tsv` is the busiest run's folder and ticket id, not the situation of the call. The script
  copies no free text from tickets, logs or run files (titles, save names, paths): a run is named by its folder and
  ticket id only.
- Hand-written proxy hooks (`proxy/src/proxy_hooks*.cpp`, `proxy_lua.cpp`) were not audited for local answers that
  skip the counters, nor for calls the proxy makes on its own initiative; the ones read (WorldBuilder Lua methods,
  `Push/GetCv*Instance`, the minimap fog's `GameplayFOWChanged` watch) serve an EXE call or watch a served one. `[I]`

## 12. Live coverage where the stored runs are thin (ticket 5303, epic 5300 W2, 2026-12-02, finished 18:28 EST)

Goal: move methods of section 11's gap list from "not seen" to "seen", each with its situation, thread and rate
class. Data: `tools/ifcat/evidence/5303/` (schema `ifcat-1`; `seen.tsv` with `thread`, `rate_class`,
`situation_class`, `new`; `method-situations.tsv`; `per-interface.tsv` with `gained`; `runs.tsv`).

### 12.1 Method `[C, proxy/src/proxy_rt.cpp read 2026-12-02]`

- The proxy's totals file `vpproxy-calls.tsv` is written only by an orderly shutdown (and on `Fatal` or an unload
  without `SetDLLIFace(NULL)`); the harness's `cli.py stop` ends the EXE by a terminate, so a harness run keeps the
  server's `proxy-calls.tsv` but not the proxy's totals. The proxy's **snapshots** survive: each signal of
  `Local\VPProxySnapshot_<pid>` (`proxy/tools/proxy_snapshot.py --pid P --label L --log-dir D`, counters on, the
  proxy's default `counters=1`) appends, at the next frame or `Update`, one block to `vpproxy-snapshots.tsv` (frames,
  and calls per holder interface, direction out / in / local and channel ui / core / aux) and one to
  `vpproxy-snapshot-methods.tsv` (per method key: out, in, local since the previous snapshot).
- So every situation of this ticket ends with a labelled snapshot `<situation_class>:<words>`, and one more is taken
  before the stop: the window gives the situation of each call, its rate (calls per frame of the window) and its
  thread (the channels of the method's possible holder interfaces in the window; exact when one holder had one
  channel). Labels of other tickets' runs are never copied (free text); their situation is ours, per run.
- Commands: `python -I tools/ifcat/live/collect_live.py copy --src <finished run folder> --dst <own folder>` (refuses
  a folder written in the last 10 min), `python -I tools/ifcat/live/collect_live.py collect --runs <runs.tsv>`
  (columns path, run_id, situation_class, situation, origin), and for scripted situations
  `python -I tools/ifcat/live/run_chunks.py -i <inst> --pid <EXE pid> --log-dir <run folder> --lib
  tools/ifcat/live/lua/net_orders.lua --class net --names-from NetOrderNames --call "NetOrder('{name}')" --out <tsv>`
  (one Lua chunk per order through the channel, one snapshot after each). The two Lua libraries
  (`net_orders.lua`, `situations.lua`) were written offline and are not yet verified live `[I]`.
- Rate class rule `[I]`: more than 1.5 calls per frame busier; 0.5-1.5 per frame; at most 2 calls once; at least one
  per turn played per turn; else per event.
- The proxy itself calls `ICvPreGame1::quickMovement`, `ICvGame1::IsOption` and `ICvPlayer2::IsOptionKey` (its pacing
  glue and update poll; W1 #27200): the column `patch_caller` marks them and they never count as new EXE evidence.
- A snapshot needs a game in which the proxy is loaded: at the base main menu (no mods active) the EXE runs the
  game's own DLL and no proxy exists (`proxy_snapshot.py`: no event) `[L]`.
- In the modpack form the proxy is loaded at the main menu, but a snapshot signalled in the front end (menus, the
  multiplayer lobby, setup screen and staging room) is not written until the game's first frame: the proxy serves
  the event only at a frame or `Update`, and `vpproxy-snapshot-label.txt` keeps the LAST label signalled, so every
  front-end window merges into one block named after the last front-end label `[L, S8, 2026-12-02]`. Front-end calls
  therefore get the situation "front end up to the game's start", not one screen.

### 12.2 H0: finished runs of other tickets (2026-12-02 03:45 EST)

506 finished local EXE runs with a named build (W0's counted local runs, `C:/c5-64bit-work` and `F:`; ticket 5087's
folders left out while its take runs) copied read-only (179 MB) and collected: 658 of 999 methods seen, 181 of them not
in W0's repository runs: the same set as W0's local columns (section 11.3), as expected. Their proxy side: 150 runs
with `vpproxy-calls.tsv`, 70 from snapshots only, 286 server side only. Their windows are whole runs, so the thread is
exact for only 77 methods (543 by holder interface) and the situation is the run's; the targeted runs (12.3) give the
per-situation windows.

### 12.3 Targeted situations

Planned 2026-12-02 03:25 (S1-S8). Run so far (2026-12-02 12:45-13:52 EST, `[L]`): S3, S2 and S4 on the test copy
c5h-55-c (VP 5.5 mods form cp,vp,eui, EXE 26577625) with the 0.1b6h1 installer as rebuilt in pass 4 laid
(`VP64-Patch-0.1b6h1-for-VP5.5.exe`, SHA-256 ff72a8aa...; x64 DLL pin `d351d20b3`, release; proxy defaults
`counters=1`, `local_answers=1`), driven by `tools/ifcat/live/drv_5303.sh`; removed after, saves back by hash.

| Run | Situation | Set-up |
|---|---|---|
| s3a-s3d | net: ~45 human orders sent as the UI sends them (`Network.Send*`, `Game.Do*`), one snapshot each | copy `C5H-5303-MEDIEVAL-T200` of `HI-KIT-MEDIEVAL-LARGE-55-T200` (Large, turn 200) |
| s2m, s2a | mod_reload: mods activated from the menu; exit to the main menu and back | the copy's own last autosave (turn 10) |
| s2b | new_game Small Continents, Medieval start, Quick, Deity, 150 turns, two map options; then S4 combat: Quick Combat off, war, techs and units by Lua, ranged, air and melee orders as net messages, a city captured and puppeted, a UI save | new game |
| s2c | new_game Duel Pangaea, Industrial start, Marathon, Settler; one turn; a UI save | new game |

Result: the 8 runs see 544 of 999 methods; **127 are new against W0's repository runs and 33 were never seen in any
stored run**, all net message handlers (`ICvNetMessageHandler1-3`: buy plot, sell building, rename, city focus,
gifts to city-states, buyout, ransom, diplomatic vote, great person choices, liberate, return civilian, extended game,
religion, faith purchase, coup, ignore warning, archaeology, league votes and proposals, goody choice, great-work
swaps, ideology change), each called once on the ui thread in its own window. With the 506 harvested runs: 691 of
999 seen; 693 with W0 (`per-interface.tsv`, column `gained`). Of the 74 `ICvPreGame1` methods W0 saw only in local runs,
the new games reconfirm 49 (era, speed, handicap, max turns, map options); the multiplayer setters (`setEmailAddress`,
`setGameName`, `setBandwidth`, `setAlias`, ...) were left for S8 (seen there, below). `ICvPlot1`'s route getters (`GetRouteType`,
`IsRoutePillaged`, `IsTradeRoute`) were not seen on the product path `[I: the server draws the roads, so the EXE no
longer asks for them; the older local runs that saw them ran other configurations]`.

Not reached: the multiplayer and hot-seat setup screens. On this copy the modded main menu loads the last save by
itself after every mod (re)activation (`Lua.log`: "MainMenu: Load the last game save"), so no click reaches them
`[L]`; S8 (two copies, an INTERNET game) covers the multiplayer side.

Game ends in the session, each root-caused or recorded (D185):

- **Four DLL stops from this ticket's own test orders** `[C, the DLL source at the pin and crashes.log /
  dll-fatal.txt]`. The handlers trust a net message the stock UI sends only in the right state, so a peer could send
  them: (1) and (2) `ResponseArchaeologyChoice` with any choice and no finished dig: `CvPlayerCulture::
  DoArchaeologyChoice` takes the plot from `GetNextDigCompleteArchaeologist` (NULL) and reads its artifact
  (`CultureHelpers::GetArtifact` -> `GetArchaeologicalRecord`) before its switch: access violation reading 0x1bc;
  (3) `ResponseStageCoup` with spy index 0 and no spy: the x64 build's fatal check `uiSpyIndex < m_aSpyList.size()`
  (`CvEspionageClasses.cpp:3604`); (4) `ResponseChangeIdeology` with no ideology: the fatal check
  `eOldBranchType != eNewBranchType && ...` "Illegal time for Ideology change" (`CvPolicyClasses.cpp:5630`). The
  32-bit DLL has the same code `[I: not run on stock]`. The chunk library now leaves archaeology out and sends the spy
  and league orders only when the game has a spy or a league; risky orders go last.
- **A stale driver**: the first `run_chunks.py` went on after its game had died (each Lua call waits 30 s) and fed
  the next game (stop 3); the runner now stops at the first unanswered call, and a `STOP` file beside its output ends
  it.
- **One server death not caused by the test, not root-caused** `[L]`: the copy's autosave `AutoSave_0009 BC-3640`
  (SHA-256 11cbf94d...) loaded by the menu at the first mod activation played; after `Events.ExitToMainMenu()` the
  mods reloaded, a new server booted, the menu loaded the same file again and the server died in `ICvGame1::Read`
  with an unhandled C++ exception (13:24:57; the database check before it IDENTICAL, the save-variant check passed).
  Evidence kept locally (`C:/c5-64bit-work/5300/w2/crash-5/`); passed to the lead for a bug ticket.
- On every stop the proxy's failure route worked (report, D33 "no play", exit 3), but `vp64helper.exe` did not start
  ("CreateProcessW error 1114") on these cloaked harness launches, so no popup showed `[L]`; not checked further.

**Part 2 (2026-12-02 14:46-16:13 EST, wH-5300, GO #27596)** `[L]`: S5, S1, S6 and S7 on the same test copy
c5h-55-c with the same 0.1b6h1 pass-4 installer laid (VP 5.5 mods form cp,vp,eui, EXE 26577625, x64 DLL pin
`d351d20b3`, release; proxy defaults); saves, `UserSettings.ini` and `GraphicsSettingsDX11.ini` back by hash after.
Run outputs `C:/c5-64bit-work/5300/w2b/inst-c5h-55-c/logs-<run>/` (local).

| Run | Situation | Set-up |
|---|---|---|
| s5 | diplomacy: `UI.GetNumCurrentDeals` / `GetNumHistoricDeals` / `Load*Deal` for every major, a scratch deal built as `TradeLogic.lua` builds it; two AI leader screens opened by `DoBeginDiploWithHuman` and driven by clicks (Trade, an AI item, "What do you want for this?", the AI's offer accepted; Discuss and one statement; Demand with an item, refused); a promotion by `Game.HandleAction` and a queued multi-turn move | copy `C5H-5303-MEDIEVAL-T200` (Large, turn 200) |
| s1a | the release journey `release-basic-55.jsonl` replayed by `hi.py replay --route product` at 1920 x 1080: menus, load, found, 10 turns, save, load, EXIT (an orderly exit: the proxy wrote `vpproxy-calls.tsv` itself) | `HI-0766-BASIC55-T0`; 64 steps, exit 0, 654 s |
| s1b | `release-large-55.jsonl` the same way: load, move, attack, city screen, pans, main menu | `HI-4506-LARGE-SCENE-55`; 21 steps, exit 0, 429 s |
| s6 | strategic view on, key pans, wheel zooms, a plot click, off; then victory by `Game.SetWinner` and the end screen | the S5 copy again |
| s7 | a new game on the stock World Builder map Americas (Small, 5 AIs, Quick), capital founded, 5 turns | new game (5100's and 5093's fixes are in 0.1b6h1) |

Result: with part 1 and the harvest, **706 of 999 methods seen, 15 more than after part 1** (519 runs): ICvDealAI1
`DoEqualizeDealWithHuman` (the "What do you want for this?" button) and `DoHumanDemand` (Demand), ICvDiplomacyAI1
`GetDiploStringForMessage`, ICvPlayer1 `GetDiplomacyAI`, ICvGameDeals1 `GetTempDeal` / `SetTempDeal` (the leader
screen's trade, ui thread, once each) and `GetHistoricDeal` / `GetNumHistoricDeals` (the UI's deal lists), ICvVictoryInfo1
`GetType`, ICvGameContext1 `GetVictoryInfo`, ICvTeam1 `GetLeaderID` (the victory, once), and in the strategic view
ICvBuildInfo1 `GetImprovement`, ICvGameContext1 `GetNumBuildInfos`, ICvPlot1 `GetBuildProgress` / `GetBuildTime`
(busier than once a frame while the view is up: the strategic view's improvement-in-progress icons). Not seen though their
screens were used `[L]`: ICvDeal1's getters and `ICvGameDeals1::FinalizeDeal` / `AddProposedDeal` `[I: the deal
objects the UI's Lua uses are the DLL's own Lua deal, and accepting the AI's offer goes through the DLL's Lua and a net
message, not the EXE's interface]`, ICvPromotionInfo1, ICvMissionData1, ICvVictoryInfo1 `GetDescription`, and the World Builder map
loader beyond W0's 3 methods: the skill's front end names the map directly, so the setup screen's map preview
(`GetMapPlayers`, `PreviewPlayableCivCount`, ...) never ran; the release journeys added no method (their methods were
already in the harvested journey runs). Snapshots taken while an AI leader screen or the end screen is up are not written
until the next game update, so those windows merge (labels "discussion statement answered", "demand made" cover the
whole screen) `[L]`.

**A deadlock caused by the test, root-caused** `[C: thread stacks by cdb -pv, kept in the private folder; I: which
locks]`: at 15:45 the EXE's window stopped answering (hangprobe: hung 20 s of 20; both processes idle; the server's render
loop alive) after `EndGameMenu`'s tab callbacks (`OnDemographics`, `OnRanking`, then `OnReplay`) were called through
the Lua channel. The channel runs its chunks on the game-core thread (inside the game's update), not the UI thread;
`OnReplay` shows the replay viewer, whose show handler builds the replay from the current game on that thread. The UI
thread waited on a critical section held by the channel's Lua thread, which waited on a critical section held by the UI
thread (ABBA). Not a product fault; ended once with `cli.py stop --coordinator-override` (MC-B #27807, saves settled).
**Rule**: never call a UI context's callbacks or show a UI screen through the Lua channel; arm them on
`Events.LocalMachineAppUpdate` from that context's state (as `ArmToggle` in `tools/ifcat/live/lua/situations.lua` and
`server/evidence/0844/sv_0844.sh` do), or click.

Commands (part 2): `drv_5303.sh <inst> inibak | hires | inicheck` (the two ini files by SHA-256; the journeys' 1920 x
1080) and `drv_5303.sh <inst> journey <trace> <start save> <name>` (a release journey from the main menu on the product
route, as the take's stage plays it); `STATE5303=MiniMapPanel NAMES5303=StrategicOn drv_5303.sh <inst> chunks
tools/ifcat/live/lua/situations.lua other "Situation('{name}')" - <tag>` (the strategic view toggle);
`drv_5303.sh <inst> new "map=Americas;size=WORLDSIZE_SMALL;ais=5;..."` (a World Builder map). TRAP: never pipe a
`drv_5303.sh` phase into `tail -0` (the pipe closes at once and the phase dies of SIGPIPE before it copies anything).

**S8, multiplayer (2026-12-02 17:27-18:28 EST, wI-5300, MC-B GO #27796 / #27907)** `[L]`: the pair of test copies
c5h-55-mpk (host, C:) and c5h-55-mpk2 (joiner, F:), both VP 5.5 modpack form (no mods), EXE 26577625, the same 0.1b6h1
pass-4 installer laid on both (x64 DLL pin `d351d20b3`, release; proxy defaults), the test copies' networking on
(`server/evidence/0864/gbe_lan.sh`, the joiner as a second account), hidden, `C5_FRAME_CAP_AFTER=shell_composite.dll`.
Driver `tools/ifcat/live/s8_mp.sh` (phases up, menus, lobbyhost, lobbyjoin, start, orders, turns, exit, collect, down)
with the order library `tools/ifcat/live/lua/mp.lua`. An INTERNET game on one machine (runbook 3.20a: LOCAL NETWORK
joins fail between two copies on one machine): host MULTIPLAYER, STANDARD, INTERNET, setup screen, Host Game (Continents,
Small, Quick, Ancient, the copies' saved settings), staging room; joiner the same lobby, Join, Ready; Fill with AI (4 AI);
the host's Ready. Both in game at 18:12 (turn 0, `Game.IsNetworkMultiPlayer()` true); on each side FoundCity, Research,
MoveWarrior, Chat, RenameUnit, Produce, Fortify through the Lua channel as the UI sends them; turns 1-3 ended by both
humans (`CONTROL_FORCEENDTURN`); both closed by `UI.ExitGame()` through the channel after the newest multiplayer
autosave settled, so the proxy wrote its totals itself. Runs `local:5303-s8h` (host run `20261202-173405-7388-1`) and
`local:5303-s8j` (joiner run `20261202-174303-37132-1`); outputs `C:/c5-64bit-work/5300/w2b/inst-<copy>/logs-s8-<host|join>/`
(local, with the EXE's `net_message_debug.log`, `net_connection_debug.log` and `Lua.log`).

Result: **711 of 999 methods seen (521 runs), 5 more than after part 2**: ICvNetworkSyncronization1 `SyncCities`,
`SyncPlayers`, `SyncUnits` (once per player per turn end in a network game, ui thread) and ICvPreGame1
`setCivilizationKeyPackageID`, `setLeaderKeyPackageID` (24 calls each, ui thread, on the JOINER only, in its
front-end window; `[I]` the slots' civilization and leader packages set from the host's settings received over the
network, since the host and every single-player run only read them). **The ten ICvPreGame1 methods so far seen only in harvested runs are all seen in both S8 runs**,
on the ui thread, in the front-end window (menus to the game's start; one block, 12.1): `setAlias`, `setBandwidth`
(string form), `setEmailAddress` (string form), `setGameUpdateTime`, `setQuickHandicap` (string form), `setQuickstart`,
`quickstart` once each per run; `multiplayerAIEnabled` 14 calls on the host (staging room with AI slots; not on the
joiner); `civilizationKeyAvailable` 26 on the host and 14 on the joiner `[L]`. That the seven once-per-run setters are
the EXE copying its user settings into the pregame at the front end's start, not a multiplayer screen, is `[I]`: they
come once per run in the 55 harvested runs too, most of them single-player modpack runs, and S8's front-end windows
merged, so the screen is not measured. Their per-frame rate class in `method-situations.tsv` is an artefact of the
one-frame merged window. The overload forms `setBandwidth(BandwidthType)` and `setQuickHandicap(HandicapTypes)` stay
not seen. Net message handlers in the two-human game (each order runs the handler on BOTH machines, the remote one in
the sender's window or the next): ICvNetMessageHandler1 `ResponsePushMission` (found, move), `ResponseRenameUnit`,
`ResponseCityPushOrder`, `ResponseDoCommand` (fortify), `ResponseUpdateCityCitizens` (the city's founding),
`ResponsePlayerOption` (12 in the host's front end, 36 at the load), ICvNetMessageHandler2 `ResponseResearch`; none of
them new (S3 saw them in single player). ICvNetworkSyncronization1's `Clear*Deltas` run at every turn end and once at
the load.

Seen in S8, not caused by it (both known, 5125's 4.4 in `multiplayer-missing-dlc.md`): `ICvEngineUtility1::send{City,
Unit,Player}SyncCheck` UNSERVED at the first turn end (the server does not serve them); one `scratch Lua error:
kRt_LuaCall: Invalid instance!` per machine. No box, no crash; both servers `result: passed`; no out-of-sync line in
either `net_message_debug.log`. TRAP `[L]`: the joiner c5h-55-mpk2 on a saturated F: needed 30 min to its main menu
(`stopwatch.log`: `SetActiveDLCandMods` 276 s, then `LoadUnitLibraries via Database` about 20 min with the main thread
not answering; the host on C: 22 s and 8 s); `s8_mp.sh lobbyhost` sets up the host's staging room while the joiner
loads, `lobbyjoin` joins later (the INTERNET game stayed listed 10 min). On the modpack form a game autosaves to
`Saves/` (single or multi), not `ModdedSaves/`: S8 snapshotted every save under both (`server/evidence/5125/snap_saves.py`
form) and put them back by hash. A `config.ini` backup taken after an install keeps the installer helper's six
`[DisableSystems]` keys at 1 (`Decal`, `Forest`, `FOW`, `FluidFOW`, `YieldIcons`, `DistanceFog`); `tools/ifcat/live/cfg_fix.py
FILE MANIFEST_SHA --write` sets them back to 0 and writes only when the result has the manifest's hash (done on
c5h-55-mpk2 before the run: b413cae4 -> 65ee80bc).

### 12.4 Coverage gain per interface against W0 `[C, tools/ifcat/evidence/5303/ against tools/ifcat/evidence/5301/, 2026-12-02 18:24 EST]`

Final table: 521 runs (15 own live runs S1-S8, of which 2 are the multiplayer pair; 506 finished runs harvested
read-only), **711 of 999 methods seen**: 232 more than W0's 66 repository runs (479), and **51 more than W0 with its
local runs (660)**; no method W0 saw is lost. Of the 711, 68 rate once, 270 per turn, 293 per event, 28 per frame, 52
busier (section 12.1's rule); thread: 105 ui only, 21 core only, the rest on more than one channel or by holder (14
with no thread: server-side counts only). Per interface (`per-interface.tsv`: `methods`, `seen`, `w0_seen` =
repository runs, `gained`):

| Interface group | Methods | W0 (repository) | W2 | Gained | Never seen before W2 (vs W0 with local runs) |
|---|---|---|---|---|---|
| `ICvNetMessageHandler1-3` (net messages) | 64 | 7 | 50 | 43 | 33 |
| `ICvPreGame1-2` (setup) | 215 | 84 | 164 | 80 | 2 (`setCivilizationKeyPackageID`, `setLeaderKeyPackageID`, joiner only) |
| `ICvGameContext1` | 139 | 71 | 93 | 22 | 2 |
| `ICvPlayer1` | 62 | 40 | 52 | 12 | 0 |
| `ICvPlot1` | 54 | 29 | 41 | 12 | 2 |
| `ICvGame1` | 79 | 47 | 57 | 10 | 0 |
| `ICvUnit1` | 43 | 33 | 39 | 6 | 0 |
| `ICvGameDeals1`, `ICvDealAI1` (trade) | 20 | 9 | 15 | 6 | 6 |
| `ICvNetworkSyncronization1` | 9 | 5 | 8 | 3 | 3 (`SyncCities`, `SyncPlayers`, `SyncUnits`) |
| `ICvWorldBuilderMapLoader1-2` | 24 | 1 | 4 | 3 | 0 |
| `ICvNetInitInfo1`, `ICvWorldInfo1` | 8 | 0 | 8 | 8 | 0 |
| `ICvCivilizationInfo1`, `ICvMinorCivInfo1`, `ICvMap1`, `ICvRandom1` | 49 | 26 | 36 | 10 | 0 |
| 15 more interfaces (`ICvPathFinderUpdate1` +3; info records, `ICvCity1`, `ICvTeam1`, `ICvGameAsynch1`, `ICvMissionData1` +1 each) | 110 | 58 | 75 | 17 | 3 (`ICvBuildInfo1`, `ICvTeam1`, `ICvVictoryInfo1`) |
| 27 interfaces with no gain | 123 | 69 | 69 | 0 | 0 |
| all 63 | 999 | 479 | 711 | 232 | 51 |

Interfaces with no own method seen: W0's 14 (repository runs) are now **4**: `ICvGameContext3`, `ICvGameOptionInfo1`,
`ICvPlayer3`, `ICvPromotionInfo1`. Newly seen: `ICvGameSpeedInfo1`, `ICvHandicapInfo1`, `ICvMissionData1`,
`ICvNetInitInfo1`, `ICvPathFinderUpdate1`, `ICvPolicyInfo1`, `ICvUnitCombatClassInfo1`, `ICvVictoryInfo1`,
`ICvWorldBuilderMapLoader2`, `ICvWorldInfo1` (most of them already seen in W0's local runs; `ICvVictoryInfo1` new in
S6). The Architect's weak spots: net message handlers 7 -> 50 of 64; WorldBuilder map loader 1 -> 3 of 23 (the
setup screen's map preview never ran, 12.3 part 2); pregame 84 -> 164 of 215.

### 12.5 What W2 did not reach (2026-12-02) `[L for what ran; the rest not run]`

- **Hot seat: not reached.** On the mods-form copy the modded main menu loads the last save by itself after every mod
  (re)activation, so no click reached the hot-seat or multiplayer screens (12.3); the multiplayer side ran on the
  modpack-form pair (S8), hot seat was not tried there for lack of place time. Its own pregame setters stay unproved.
- **Multiplayer ran with the patch on** (S8, two humans, INTERNET, both servers passed, no out-of-sync line), so the
  counting build of the 32-bit DLL under the stock EXE (acceptance point 4's fallback) was not needed and not made.
- Not run: scenarios, the single-player advanced setup screen by clicks (the new games of S2 and S7 were set up by
  the driver's front-end assets, `drv_5303.sh new`; the multiplayer setup screen ran in S8), observer mode, the replay
  viewer (its call through the Lua channel caused the 12.3 deadlock; the victory and end screen were counted), the
  tuner. Air strike, a nuclear strike, ranged attack and city capture ran (S4 inside s2b), quick save and load ran (s2b,
  s2c, S1).
- Front-end windows merge into one (12.1), so front-end methods carry "front end up to the game's start", not a screen.
- The thread is exact only where one holder interface had one channel in the window; otherwise it lists the channels
  of the window (`thread_how` in `seen.tsv`).

### 12.6 Runbook lines (COMMON 32, all `[L]` 2026-12-02)

- A labelled window before every launcher stop: `python -I proxy/tools/proxy_snapshot.py --pid <EXE pid> --label
  <class>:<words> --log-dir <run folder>` (`drv_5303.sh <inst> stop` takes `other:before-stop` itself, then
  `cli.py stop`); without it the calls after the last snapshot are lost on a harness stop (12.1).
- Before relaunching a game a chunk run was feeding: `touch <W5303>/inst-<inst>/STOP` (the `STOP` file beside
  `run_chunks.py`'s `--out`; the runner ends before its next call), so a stale runner cannot feed the next game (12.3).
- Never pipe a `drv_5303.sh` phase into `tail -0` (SIGPIPE kills the phase before it copies anything).
- UI callbacks and UI screens only armed on `Events.LocalMachineAppUpdate` from the context's own state (`ArmToggle` in
  `tools/ifcat/live/lua/situations.lua`) or clicked; never called through the Lua channel (it runs on the game-core
  thread and deadlocked the EXE, 12.3).
- Multiplayer coverage on the mpk pair, from the worktree root: `bash tools/ifcat/live/s8_mp.sh up | menus | lobbyhost |
  lobbyjoin | start | orders FoundCity,Research,MoveWarrior,Chat,RenameUnit,Produce,Fortify | turns N | exit |
  collect TAG | down` (environment `W5303` work folder, `C5_OWNER5303` owner, `EXE5303` installer; about 60 min with a
  slow F: joiner). TRAP: a joiner on a saturated F: took 30 min to its main menu; set the host's staging room up
  meanwhile with `lobbyhost`.
- A `config.ini` left with the installer helper's six `[DisableSystems]` keys = 1: `python -I
  tools/ifcat/live/cfg_fix.py <config.ini> <manifest sha256 from user.manifest.tsv> --write` (writes only when the
  result has the manifest's hash).
- Collect: `python -I tools/ifcat/live/collect_live.py collect --runs <runs file>` (columns path, run_id,
  situation_class, situation, origin) rebuilds `tools/ifcat/evidence/5303/`.

## Contradictions and uncertainty

- 536 of 981 (the Architect's brief, 2026-12-02 section 3) counts 6 headless-host runs; the EXE alone: 478 of 981
  pairs, 479 of 999 methods (section 11.3, 2026-12-02).
- Section 11.3's "seen in repository or local runs 660, not seen anywhere 339" is W0's state; after W2 (section
  12.4, 2026-12-02 18:24 EST) 711 are seen and 288 not seen anywhere. The current numbers are section 12.4's.

- Interface counts: 88 ICv* / 958 virtuals / 4,417 Lua methods (2026-09-03) vs 55 interfaces / 1,106 methods / 3,481 Lua
  methods (2026-11-09). The sources do not reconcile them; the 2026-11-09 numbers are what the instrumentation covered.
- Slot-poll size: REPORT.md says ~830 of 968 inbound calls per frame; the study says "about 1,300 crossings per frame are
  the EXE constructing and destroying player wrappers", which matches the **total** per-frame crossings (1,286 in
  projection.txt = inbound + lock pairs + Lua) rather than the slot poll alone.
- Lock count wording (2026-11-10): "317 lock pairs per frame" (the 1300 brief, the handoff section 2.4, the
  architecture memory note) is 317 lock **calls** = ~158 pairs, and nearly all are re-entries, not waits (section 5).
- Nested callbacks: the architecture memory note says "~170k engine callbacks nested in notifications" and the study
  table says "~170k GetOwner/GetID/GetPlotIndex from inside notifications"; REPORT.md says 169-174k is **all**
  core-thread engine -> DLL calls per turn and only ~60k are nested in notifications.
- All "per frame" figures inherit the 9.47-`GetGameTurn`-calls-per-frame proxy; there was no Present count.

Sources: `research/sources/boundary-benchmark/REPORT.md`, `projection.txt`, `results.json`;
`research/sources/thin-client-study.html` (sections 3, 5, 7); `research/sources/memory-notes/civ5-64bit-architecture-options.md`,
`dll-unit-test-study.md`; `research/sources/REVIEW.md` sections 2, 6; `~/Documents/civ5-headless/docs/engine-contract.md`
sections 1, 2, 6 (read in place, not copied into sources).
