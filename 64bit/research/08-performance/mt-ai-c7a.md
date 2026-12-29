# Epic 5628 C7a: threat rosters, danger first reach and fog ring, sight border pass (items G11, G12, G18 of the "VP64 Multithreaded AI" build), ticket 5638

Written 2026-12-16 for lead-5638 (account A, workstation). Epic 5628 (D420), child C7a, rows G11, G12 and G18 of
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 4. The sibling C7b ([mt-ai-c7b.md](mt-ai-c7b.md)) is the
model for the frame, verify mode and the checks. Confidence marks: `[C]` read in the code (the pin's files, the fork
branch, the build's source copy `C:/c5-64bit-work/5629/src/`, read only, nothing of it run), `[L]` run here, `[I]`
inferred. Times are EST.

## 0. In brief

- **The candidate since 2026-12-18 19:58 is the lean branch `mt-ai-c7a-lean-b10c` `ff2f4162f` on the pin `f3ecf56a4`: G18 and the fog
  ring of G12, without G11 and the first reach (section 0b).** Not on the fork; same clone, bundle
  `C:/c5-64bit-work/5638b/mt-ai-c7a-lean-b10c.bundle` (SHA-256 `96d63ca7...`, needs `f3ecf56a4`).
- **The full child, kept as it was: `mt-ai-c7a-b10c` `7591afa5e` on the pin `f3ecf56a4`**
  (beta 10's batch 3), section 0a. It is NOT on the fork: it stands in the clone `C:/c5-64bit-work/5638b/dll` and in the
  bundle `C:/c5-64bit-work/5638b/mt-ai-c7a-b10c.bundle` (SHA-256 `f324f8fe...`, verified; it needs `f3ecf56a4`). The MC
  orders the push with a pin batch. The branch `mt-ai-c7a` below is the earlier form on `cd49e5a20`, kept as it was.
- **Branch:** fork VoxPopuliTeam/VP64 `mt-ai-c7a`, cut from C1's `mt-ai-c1` `dea0fcb57` (on the x64 0.1b9d pin
  `cd49e5a20`). Define `VP64_MT_AI_C7A` (needs `VP64_MT_AI_C1`; the marker `VP64MtAiC7a.h` has its row in
  `tools/x64-dll/build.py`). Commits:

  | Commit | What | Author |
  |---|---|---|
  | `634081bed` | the frame: `VP64MtAiC7a.h/.inl`, the sites table, `On()`, the verify switch, the counters, the per-update scope, `CvGame.cpp` hooks | our own |
  | `6c9431377` | G11 threat rosters | OberjarlMagnus |
  | `d118076d9` | G18 sight border pass (worker A's `fc80c93b2`, cherry-picked) | OberjarlMagnus |
  | `a36a6aa58` | G18 test switch `VP64_MT_AI_C7A_SIGHT_MIN` (thresholds for small identity games) | our own |
  | `5f6245833` | G12 part 1, the fog ring (worker B's `f5e75c468`) | OberjarlMagnus |
  | `ddefcd849` | G12 part 2, the first reach (worker B's `e7a55c1ae`) | OberjarlMagnus |
  | `5aaf2ad98` | the first reach's frame calls declared in `VP64MtAiC7a.h` | our own |
  | `a94bcd9e7` | review finding R1: player and team setters block the first reach too; a site comment | our own |

- **Keys**, all off by default, read by C1's accessor from environment variables (`1` or `on`, any case) until ticket
  5645 points the reader at `VP64Options.ini [Performance]`: G11 `AiThreatRosters` (`VP64_AI_THREAT_ROSTERS`), G12
  `AiDangerFirstReach` (`VP64_AI_DANGER_FIRST_REACH`), G18 `AiSightFastPass` (`VP64_AI_SIGHT_FAST_PASS`; threaded: also
  needs `AiWorkerThreads` = `VP64_AI_WORKER_THREADS` 1-16).
- **Guard** `[C]`: every site asks `VP64MtAiC7a::On(site)` = C1's `VP64MtAi::ItemOn` (key on, lanes > 0 for G18, not
  multiplayer, `CvGame::IsGameCoreUpdate()`, `MOD_CORE_DEBUGGING` off). Multiplayer, the UI thread and worker threads
  run stock.
- **Rule each item keeps** `[C]`: with the key on, every answer equals stock's and no stock call with a side effect is
  skipped unless the shortcut makes it itself or shows it has nothing left to do (section 2).
- **Result of the oldpc series (2026-12-19 00:42, section 8e): all four pairs OPEN.** Games identical in all four arms, but six of twelve rounds
  were disturbed (eight must stay). No gain shown, no harm shown, no proposal; both keys stay off. With every round counted no pair differs from 0.
- **State on 2026-12-18 23:25 (before the series):** lean branch on `f3ecf56a4`: linecheck, privacy, the fast build, Tiny, HUGE_0350 and H551-T200 (off, on,
  verify), D24 in four arms (section 8c) and the release-pgo build pass. **Open:** the oldpc series (all ready: 8d, rule 8b), D24 with one key alone (owed).
- **State on 2026-12-17 07:0x (first INTERIM hand-back, the old base `cd49e5a20`):** all three items ported, reviewed (no reachable difference;
  finding R1 fixed), pushed (`a94bcd9e7`). linecheck and single-unit compiles pass with the define on and off.
  x64 release-pgo build rc 0 (`92700891`). **Not yet run:** the x64 fast build (GAP), D24 tiny + standard with the keys on
  (lanes 1 and 16) and with verify mode (SLOT), and the oldpc grade A gain series (5638-O1). Commands now: section 8.

## 0a. Moved onto the pin `f3ecf56a4` (2026-12-18, lead-5638 of account B)

**What was in the pin already `[C]`:** nothing of epic 5628. `f3ecf56a4` has no `VP64MtAi*` file and
`tools/release/series/carry.tsv` no row for C1 to C12, so C1 moves with C7a as its first commit. C1's two files are the same
blobs on `mt-ai-c1`, `-c2`, `-c3`, `-c6`, `-c7a` and `-c7b` (`3061887b5`, `0e9719579`): whichever child is taken first
brings the same C1.

| New | Old | Author | range-diff |
|---|---|---|---|
| `29999c24d` C1, the executor and the keys | `dea0fcb57` | OberjarlMagnus | equal |
| `8894f1794` frame | `634081bed` | our own | equal |
| `0de67f97b` G11 | `6c9431377` | OberjarlMagnus | equal |
| `fc2eb3127` G18 | `d118076d9` | OberjarlMagnus | one line: the last `#line` of `CvTacticalAI.cpp`, 13298 -> 13297 |
| `6485c252e` G18's test switch | `a36a6aa58` | our own | equal |
| `18dd3736b` G12 fog ring | `5f6245833` | OberjarlMagnus | equal |
| `8fc79932a` G12 first reach | `ddefcd849` | OberjarlMagnus | equal |
| `0fc6b8b76` declarations | `5aaf2ad98` | our own | equal |
| `7591afa5e` review finding R1 | `a94bcd9e7` | our own | equal |

**Conflicts:** git reported none. One was silent: `6f03f36e7` (upstream's "Let support units stay put outside the tactical
search radius") makes `CvTacticalAI.cpp` one line shorter, so the `#line` after G18's last block named the wrong line. Git
applies such a block without a word; only linecheck sees it. Mended inside the G18 commit, so every commit is right by itself.

**Did a stock function the items shortcut change? No `[C]`** (`server/evidence/5638/under_5638.sh <clone> cd49e5a203 f3ecf56a4`,
output `under-f3ecf56a4.txt`, rc 0). Eleven files differ between the pins, eight of them DLL source. Every file that holds a
function of section 2 or what it calls is the same blob, except `CvTacticalAI.cpp`; there `UpdateVisibility`,
`UpdateVisibilityFromBorders`, `UpdateVisibilityFromUnits` and `GetAllPlotsInReachThisTurn` have the same text. What did
change, and why it does not touch the equality arguments:

| Commit | Change | G11, G12, G18 |
|---|---|---|
| `6f03f36e7` | `CvSupportPosition::updateMovePlotsForUnit`: staying put stays a candidate | reads a stored reach; no input of the threat, danger or sight answers. Games differ from `cd49e5a20`'s, alike with the keys on and off |
| `5e3ed4743` | speed item TA11 removed from the tactical simulation | TA11 kept its own answers; nothing of C7a read them |
| `9c6bd40ea` | `GetTopCitadelPlotsCached`: an empty queue is no longer read | no shared input |
| `e0dc5eefd` | trade difference tables and free notification slots set at reset | not read by the danger search; a reset already ends the first reach's book (`GameReset`) |
| `212cd1f41` | a window thread in `CvGlobals::init`, started under Wine only | no game state |
| the rest | `#line` numbers, the version script; the great work index checks are in both pins | none |

No new reader of the core path finder's generation or closed list (grep at `f3ecf56a4`: the missionary loop, the danger package
itself and one log line in `CvTacticalAI.cpp`, as in 2.2), and no new writer of a danger input without a package hook. So all
three equality arguments of section 2 stand as written; nothing was mended or dropped.

**Ahead:** upstream PR 13899 (open on 2026-12-18) removes unused functions from the same files. If a release brings it, run
`under_5638.sh` again at that rebuild.

**Two-thread list of C1's and C7a's statics `[C]`** (each static of the added files; the hazard: state that lives while a hook
or a lock hand-over lets the ui thread into the DLL):

| State | Written by | Answer |
|---|---|---|
| C1: `s_kKeys`, `s_bVerify`, `s_kDir`, `s_kLimits` | first use, C++11 static initialisation | constant afterwards |
| C1: `cpuGateOwner`, `cpuAsyncOwner`, `cpuShut`, the batch's `cursor`, `error`, `cancelled` | any lane | interlocked; mt-ai-c1.md |
| C1: `t_iInJob`; G12: `t_iFirstOuter` | their own thread | thread-local |
| `s_aiStats`, `s_uLast` | the game core's thread in an update | `On` refuses every other thread before it counts; the jobs count nothing |
| G18: `s_kData`, `s_pActive` | `UpdateVisibility` on the game core's thread | the pass holds only inside `UpdateVisibility`, which raises no hook and releases no lock; `Border` also asks for the pass's owner and thread |
| G12: `s_iFirstOpen`, `s_iFirstStamp`, `s_iFirstWriting` | setters of any thread | interlocked; a setter between its two ends blocks the book |
| G12: the book, depth, turn and plot count | `UpdateScope` on the game core's thread | a hook inside an update can let the ui thread call a setter: it moves the stamp, and every lookup compares the stamp |

## 0b. The lean branch: G11 and the first reach left out (2026-12-18, MC-B's #48974)

**Why: not faulty, not worth their hooks.** Both gave stock's answer every time they were compared (4,551 cities, 486 reaches, section
8a). But in five late huge turns of about 27 s G11 had 429 full city counts to shorten (under 10 ms `[I]`, 0.03 %), and the first
reach acts only until the first turn start after a load. Against that they cost 816 lines, with hooks in `CvAStar.cpp`,
`CvReligionClasses.cpp`, `CvDiplomacyAI.cpp` and every event of `VP64SpeedDanger.inl`, each to be kept right at every rebuild.

Both came out cleanly; neither shares a hook with the fog ring or G18. `range-diff` (`server/evidence/5638/range-diff-lean.txt`):

| Lean | From | Author | |
|---|---|---|---|
| `29999c24d` C1 | `29999c24d` | OberjarlMagnus | the same commit |
| `4662e323f` frame | `8894f1794` | our own | without the four sites of G11 and the first reach; the header says what was left out |
| `684477f3e` G18 | `fc2eb3127` | OberjarlMagnus | equal |
| `e27c2adba` G18's test switch | `6485c252e` | our own | equal |
| `499806ab7` fog ring | `18dd3736b` | OberjarlMagnus | equal |
| `ff2f4162f` | (new) | our own | two comments in `CvDangerPlots.cpp` name the fog ring alone |
| (left out) | `0de67f97b`, `8fc79932a`, `0fc6b8b76`, `7591afa5e` | | G11; the first reach, its declarations, its review fix |

linecheck55 OK (4 files), privacy clean `[L, 19:58]`. GAP START #49058, rc 0, ended 20:38 `[L]`: x64 fast DLL `1a398d81` (13,964,800 B,
14,336 B less than the full child's), 0 errors, 0 unresolved, narrowing 0 new; Tiny 0 -> 60 and HUGE_0350 350 -> 355 identical with the
keys off, on and in verify mode, with the same final summaries as the full child (`e6e156b0`, `30d05abc`) and the same counts for the
fog ring and G18, 0 mismatches (`server/evidence/5638/gap-lean-2026-12-18.txt`). C1's key table is untouched, so the key `AiThreatRosters` still exists and has
no reader, and the fog ring keeps the key `AiDangerFirstReach`, whose name no longer fits. Both are C1's to rename, once for all children.
The rest of this file describes both branches; what it says of G11 and the first reach holds for `mt-ai-c7a-b10c` only.

## 1. What was taken from the build, per item `[C]`

- **G11 threat rosters (adapted).** Taken: the ledger (`LabCityRoster.h` -> `VP64MtAiC7aThreat::Roster`: the first list
  index per player, fixed totals per index, stock's three passes and rounding), the group per call
  (`LabThreatGroup.h`: one roster for all cities of `CvDiplomacyAI::GetNumberOfThreatenedCities`), the ring plot from
  the city's hex coordinates taken once (the build's `VP64_MT_CITY_RING`). Changed: stock's
  `CvCity::IsInDangerFromPlayers` is left untouched (the build rewrote it as a generic lambda over a copy of stock's
  containers, `LabThreatOracle.inl`); the key-on path is a separate function `VP64MtAiC7aThreat::InDanger` (stock's text
  with the roster), used only by `GetNumberOfThreatenedCities` as in the build; the roster is set up only when the key is
  on. Not taken: the trace frame (`ThreatFrame` in `CvGame::update`, `VP64_MT_CITY_ROSTER_TRACE`), the ordering hash,
  the oracle mode 3.
- **G18 sight border pass (adapted).** Taken: the kernel (`LabSightKernel.h`: the layout of the 19 offsets per row
  parity, `Calculate`, `Publish` in stock's write order), the batch (`LabSightBatch.h`, 128 sources a job), the pass
  (`LabSightPass.h` Scope: after `UpdateVisibility`'s reset, capture every plot's `seeThroughLevel(true/false)` and the
  interior foreign-owned revealed plots as sources in plot order; at each live `UpdateVisibilityFromBorders` call the
  next source is checked against the live tile, owner team, ally team and `seeFromLevel`, then published; any mismatch
  gives stock for the rest of the pass). Kept as the build: Vox Populi games only (`MOD_BALANCE_VP`), the thresholds
  (1024 owned plots, 1024 plots revealed to the team, 1024 sources; the executor from 4096 sources, else serial on the
  game thread), the catch around the capture. Changed: the gate is `On(SITE_SIGHT_PASS)` once per `UpdateVisibility`
  (the build: a per-update `Frame` and `VP64_MT_SIGHT`); C1's `VP64MtAi::Run` with `Lanes()`; only the owning
  `CvTacticalAI` and thread get answers; verify mode by after-state (section 3), not the build's oracle hooks in every
  write of `ChangeKnownAdjacentSight` (no stock line of `CvPlot.cpp` touched; `CvPlot.h` gets one const getter of the
  raw counts); a test switch `VP64_MT_AI_C7A_SIGHT_MIN` = n sets all thresholds to n (identity runs on small maps). Not
  taken: the trace (`LabSightTrace.h`), the modes stock / serial / discard, `LabSightRawCounts`.
- **G12 part 1, the fog ring (adapted).** Taken: `LabFogOffsets.h` (`LabFog::Offsets` -> `VP64MtAiC7aDanger::FogRing`):
  for a hidden plot at least 2 from every edge, the 19 ring-2 plots of `CvDangerPlots::AddFogDanger` (the build's change
  is there, not in `UpdateDanger`) by index offsets per row parity. Changed: gated by `On(SITE_DANGER_FOG)` once per
  `AddFogDanger` (false at a load's ui-thread `UpdateDanger`: stock there); the count test `RING_PLOTS[2] == 19 &&
  MAX_CITY_PLOTS >= 19`; the increment goes to the plot's own `GetPlotIndex()`, as stock's. In the build it is always
  on.
- **G12 part 2, the first reach (adapted).** Taken: `LabFirst.h` (the book per update, the stamp, the writing count,
  the refusals, `firstJump`, the request guard `Outer`), `firstReach` of the build's `VP64SpeedDanger.inl`, the stamp
  bump at the top of every danger-package hook, the `Outer` guards in `CvPathFinder::GetPath`, `GetPlotsInReach`,
  `GetMultiplePaths` and in the missionary loop of `CvReligionClasses.cpp`. Changed: the window is "the danger package
  keeps nothing" in OUR package's terms, `!p || p->bPartial` (our `State` lives from the first `TurnStart` of a process;
  `GameReset` at every load empties it and sets `bPartial` until the next `TurnStart`), so no load notes in `CvGame`,
  `CvMap`, `CvDllGame` are needed and the window covers every load, not only a process's first; the frame is opened by
  `UpdateScope` (`DangerFirstBegin/End`) with `On(SITE_DANGER_FIRST)` in place of `LabFirst::configured()`.
  **Finding `[C]`: the build gates the whole first reach by `LabFirst::configured()`, true only for three fixed presets
  of 13 environment variables (`VP64_MT_STRENGTH`, `VP64_MT_THREADS`, ... `VP64_MT_TRADE_BOUND`) that nothing in the
  source package sets: as shipped, the build's first reach never runs** (so it contributed nothing to 5630's
  whole-build gain).

## 2. The stock functions each item shortcuts, and their side effects `[C]`

### 2.1 G11, `CvCity::IsInDangerFromPlayers` from `GetNumberOfThreatenedCities` (site `threat_roster`)

- Kept, in the same order: `isInDangerOfFalling(true)` (reads; for a city acquired less than 2 turns ago it calls
  `CvPlayer::GetPlotDanger(city)`), then `getDamageTakenThisTurn`, `getDamageTakenLastTurn`, `GetPlotDanger(this)`:
  `GetPlotDanger` runs `UpdateDangerPlotsIfDirty()`, **a lazy danger update: a side effect, kept** (the head is stock's
  text). Every unit of the 60 ring plots is visited in stock's order with the same calls (`isDelayedDeath`,
  `IsCombatUnit`, `IsCanAttackRanged`, `getTeam`, `getDomainType`, `GetPower`, `canNuke`, `GetNukeDamageLevel`,
  `getNukeInterceptionChance`, `GetGreatGeneralCount`, `GetGreatAdmiralCount`, `getOwner`); all reads.
- Skipped: per city a `std::map<PlayerTypes,int>`, three `CvWeightedVector<PlayerTypes>` (`push_back` asserts weight
  >= 0 only in non-final builds; the weights start at 0), two `vector<PlayerTypes>`, the map lookups, `std::find` over
  the general and admiral lists; `iterateRingPlots` per index (same expression: `GC.getCityPlotX/Y()[i]` in hex space,
  `xToHexspaceX`, `hexspaceXToX`, `CvMap::plot`; `RING4_PLOTS` = 61 <= `MAX_CITY_PLOTS`, so the ring-search branch of
  `iterateRingPlots` is never reached); `CvCity::getTeam` per unit (hoisted, a member read). **Side effects: none.**
- Why equal: `std::map::insert` keeps the first index of a player listed twice (the list is the offensive war allies
  plus the player, so a duplicate is possible); the roster keeps the first index too, so a duplicate's totals stay 0,
  and a general's or admiral's 11/10 on 0 is 0, as in stock where the duplicate's weight is 0. The nuke test (owner in
  the map) = `Index >= 0`. A general of a player not in the list adds nothing in either. The enemy sum is the same
  integer operations in the same order: land per index in list order with the bonus, then sea, then other.
  `CvWeightedVector::IncreaseWeight` is a plain `SetWeight(GetWeight + w)`. A list longer than `MAX_PLAYERS + 1` or with
  a player outside 0..63 runs stock.

### 2.2 G12, the fog ring in `CvDangerPlots::AddFogDanger` (site `danger_fog`) and the first reach in `VP64Danger::Reach` (site `danger_first`)

Worker B's reading `[C]`:
- Fog ring, skipped: `iterateRingPlots` (both forms: `GC.getCityPlotX/Y()[j]`, `xToHexspaceX`, `hexspaceXToX`),
  `CvMap::plot` (`coordRange`, `isPlot`). For x in [2, w-3], y in [2, h-3] every ring-2 coordinate is inside the grid,
  so `coordRange` returns it unchanged with or without wrap and the plot is `plotByIndexUnchecked(center + delta)`;
  `delta = dy*w + dx + ((p + dy) >> 1)` (checked by hand for the 19 entries at both parities). `getDomain`,
  `GetPlotIndex`: reads. The same plots get the same `m_iFogCount++` in stock's order j = 0..18. **Side effects: none.**
- First reach, what a hit skips: `VP64Danger::Search` = `TacticalAIHelpers::GetAllPlotsInReachThisTurn` ->
  `CvPathFinder::GetPlotsInReach` -> `Configure` (no danger refresh: the danger flags carry `MOVEFLAG_IGNORE_DANGER`) ->
  `FindPathWithCurrentConfiguration` (generation id +1, `Reset`, `UnitPathInitialize`, node fills, `PathCost`,
  `PathValid`, extra children, end-turn cost without `GetDanger`, statistics counters; under `MOD_CORE_DEBUGGING` a
  stopwatch and `saiRuntimeHistogram`, written and never read) and the closed-list walk with `createIndex`.
  **Side effects: the core path finder's history only** (generation id one lower per hit, leftover node data and lists,
  `m_sData`, scratch data, debug counters): exactly the class every hit of the danger package skips; the package's
  analysis (speedup-danger.md section 4: the 32-bit generation id, 4813's node refresh in `CommonNeighborIsPassable`)
  and its identical games (8.6, 8.8, 8.14) cover it `[L by 4807, not re-run here]`. Readers of the core finder's
  generation or closed list outside the package (grep): `VP64Missionary::MarkExhaustedSearch` in
  `CvReligionClasses.cpp` (the missionary guard refuses a kept reach inside its loop) and a log line in
  `CvTacticalAI.cpp` under `MOD_CORE_DEBUGGING` (the guard refuses). No Lua hook (airlift, sealift, CanMoveInto refused),
  no lazy danger update, no random draw.
- Why equal: within one update a kept reach is used only while the stamp, the unit's snapshot (`VP64Danger::Snap`,
  by value), team, turn and plot count are unchanged and no core-finder request is open; any danger-package hook
  anywhere moves the stamp (the package's hook set is complete for its own cache, which is invalidated by region; G12
  voids everything on any event, so it is coarser). Entries never outlive the update.
- **How much it can touch `[I]`:** only updates from a process start or a load to the next `TurnStart`: in a 20-turn
  series from a save at most the first turn. Upper bound about 0.27 % of such a series (the package's 5.45 % on the
  same save, speedup-danger.md 8.11, times 1/20), likely less (events are very frequent and lookups inside path
  requests are refused). Worker B's suggestion, outside this row: let the danger package itself cache from the first
  core update after a load.

### 2.3 G18, `CvPlot::ChangeKnownAdjacentSight` from `UpdateVisibilityFromBorders` (sites `sight_pass`, `sight_apply`)

Worker A's reading of the pin's `CvPlot.cpp` 1931-2197 `[C]`, checked by an offline model `[M]` (a Python
transcription of stock's call and of the kernel; it tests the transcription, not the compiled DLL):
- Range 1: `iRangeWithOneExtraRing` = 2; the walk visits the center, ring 1 (6 plots) and ring 2 (12) by
  `plotXYWithRangeCheck`; `shouldProcessDisplacementPlot(..., NO_DIRECTION)` is always true. Center: increment, then
  scratchpad 0. Every visited plot is written once, write before increment.
- Ring 1: the only inward plot at distance 0 is the center (0, written in this call): level `max(0, inner)`, increment
  when `inner > 0 || seeFromLevel(T) >= 0` = kernel slots 1-6.
- Ring 2 corner: one inward plot (ring 1, same direction): `max(a, outer)`, increment when `a < outer` (the center test
  is off on the extra ring) = `Outer(a, a, t)`. Between corners: two inward plots; **stock's float test
  `fFirstDist - fSecondDist > 0.05` is never decisive**: the positions are linear in hex coordinates, the two inward
  plots' midpoint lies on the line, so the difference is exactly 0.0 (every operand a multiple of 0.5); stock takes the
  "equal" branch when a != b and the single branch when a == b; `Outer(a, b, t)` gives both. Ring 1 values are never
  half blocked (the capture refuses `inner >= 0x01000000`) or -1, so those branches are unreachable for interior range 1.
- Order: ring 1 NE, E, SE, SW, W, NW; then one NE step from NW to the plot between NW and NE (slot 18), then 7..17 =
  `Publish`'s order. Offsets: `dy*width + dx + floor((2+p+dy)/2) - 1` = `plotXY`'s difference for y >= 2.
- Every scratchpad read in the call is a value written earlier in the same call, so the result does not depend on
  stale values from earlier border or unit calls.
- Model, 2026-12-16 20:40: 300 random maps 8..40 x 8..30 with and without wrap, random heights and stale scratchpads,
  81,198 sources, 0 mismatches in the full sequence of writes and increments; every float test exactly 0.0; a mutated
  kernel fails 1,544 of 1,544 (`C:/c5-64bit-work/5638/notes/part-A-model.py`, scratch).
- Skipped (reads only): `seeThroughLevel`, `seeFromLevel` (the pass calls both too, more often), `plotXYWithRangeCheck`,
  `plotXY`, `xToHexspaceX`, `hexspaceXToX`, `CvMap::plot`, `coordRange`, `hexDistance`, `plotDistance`,
  `plotDirection`, the direction tables, `shouldProcessDisplacementPlot`, `GetKnownVisibilityScratchpad`. The real
  `IncreaseKnownVisibilityCount` (saturating at 255) is called with the same arguments in the same order, and the same
  scratchpad values are written in the same order. The scratchpad is read only in `ChangeKnownAdjacentSight` (grep), so
  every interleaved unit call sees the same scratchpad. The capture adds reads only (`isRevealed`, `getTeam`,
  `getOwner`, `isMinorCiv`, `CvMinorCivAI::GetAlly`, `getOwnedPlots`, `GetNumRevealedPlots`). **Side effects: none.**
- Capture against the live calls: same filter and plot order as `UpdateVisibility`; between the capture and a call only
  known-visibility counts and the scratchpad change (unit and trade-unit sight); an edge plot goes to stock without
  using a source; a mid-pass fallback is exact (earlier publishes wrote what stock would).
- Threads: jobs read only the captured arrays and write their own result slots; job j = sources [128j, 128j+128), not
  depending on lanes; a false `Run`, `!report.ok` or an incomplete report = no pass.

## 3. Verify mode and counters `[C]`

`VP64_MT_AI_C7A_VERIFY=1` (read once per process): where a site can, it computes its own answer and stock's, uses
stock's, and counts. `VP64_MT_AI_C7A_DIR` = a folder: `VP64MtAiC7a-<pid>.txt` is rewritten there at most once a second
from `CvGame::update` and at `CvGame::uninit`: the keys, `lanes`, `verify 0|1`, and per site calls, taken, compared,
mismatches. `server/evidence/5638/counters_5638.py <dir>` sums a folder.

| Site | Calls / taken | Verify compares |
|---|---|---|
| `threat_roster` | one call per `GetNumberOfThreatenedCities` with the key on / per city assessed past the head | stock's `IsInDangerFromPlayers` for the same city |
| `threat_ring` | (none) | each ring plot against `iterateRingPlots` |
| `danger_fog` | `AddFogDanger` with the item on / hidden plots answered by offsets | the 19 plots against `iterateRingPlots`, then stock's loop adds |
| `danger_first` | updates with an open first-reach frame / reaches answered from the book | on a hit stock's `Search` runs too: size and every entry (index, path length, moves left, normalized distance, position through `find`); the fresh search is returned (`taken` not counted) |
| `sight_pass` | `UpdateVisibility` with the item on / passes captured and computed | (none) |
| `sight_apply` | border calls reaching a ready pass / calls answered | stock's call runs; the 19 scratchpad values and all `MAX_TEAMS` counts of the 19 plots against the pass's answer (saturation at 255 applied); stock's result stays. Cannot see the order inside one call (it commutes) or an increment at 255 (no effect) |
| `sight_fallback` | passes given up at a non-matching live call / passes ended with sources unused | (none; expected 0) |

## 4. Results

| Check | Result |
|---|---|
| `linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C1,VP64_MT_AI_C7A` at G11 | OK, 2 files `[L, 2026-12-16 20:3x]` |
| tucheck `CvDiplomacyAI.cpp`, `CvGame.cpp`, define on / off (template 5632's `fast-on`, which defines C1) | exit 0, 0 errors, 0 warnings in the tree `[L, 20:36-20:38]` |
| G18 (worker A): model check, tucheck `CvTacticalAI.cpp`, `CvGame.cpp` on / off | model 81,198 sources 0 mismatches; tucheck exit 0 `[L, 20:40-20:47]` |
| G12 (worker B): tucheck `CvDangerPlots.cpp`, `CvAStar.cpp`, `CvReligionClasses.cpp`, `CvGame.cpp` on / off | exit 0 `[L, 20:38-20:52]` |
| All of `mt-ai-c7a` 5aaf2ad98 merged: linecheck55, 8 files | OK `[L, 20:5x]` |
| tucheck of every changed unit (`CvGame`, `CvDangerPlots`, `CvAStar`, `CvReligionClasses`, `CvTacticalAI`, `CvDiplomacyAI`) on / off (on at ddefcd849, before the declaration move) | exit 0, 0 errors, 0 warnings `[L, 20:57-21:00]` |
| x64 release-pgo at `a94bcd9e7` (`build_5638.sh rel` via `lto_5638.sh`, LTO #45611, 0.1b9d profile 175a9855 `--profile-unlocked`, `--jobs 4`) | rc 0 in 505 s (link 360 s), 0 errors, 0 unresolved, narrowing 0 new (796 sites, baseline 809); 114 of 30,175 functions unmatched (0.378 %, profile current); repeatability OK; DLL `92700891` (17,273,344 B) `[L, 2026-12-17 06:00-06:09]` |
| x64 fast build and three Tiny games on `7591afa5e` (GAP, section 8) | rc 0, DLL `0935303d`; games identical, 0 mismatches; G11 and the first reach not reached `[L, 2026-12-18 19:39]` |
| Three huge games HUGE_0350 350 -> 355 on the same DLL (GAP huge, section 8a) | identical; every site reached, 0 mismatches `[L, 2026-12-18 19:52]` |
| D24 tiny + standard (SLOT #49163, lean branch), arms off, l16, verify, l1 | PASS, 0 refused, 0 mismatches `[L, 2026-12-18 23:10]`; section 8c |
| D24 with one key alone (sgt, dgr) | **not run, owed** before any proposal that ships one key without the other (MC-B #49299) |
| Games of the oldpc series, round 1: off against all, sgt and pin | IDENTICAL, 15 tables, 217,628 rows each; 48 of 48 runs passed, 0 mismatches `[L, 2026-12-19 00:41]` |
| Gain, oldpc, `job5638.py` (TB_GRANT #49389, job `20261218-234309-6b74`), four arms, 12 rounds | **OPEN on every pair**: 6 rounds kept, 8 needed; section 8e |

## 5. Costs with the keys off (review) `[C]`

- G11: one `ItemOn` per `GetNumberOfThreatenedCities` call; the roster object is on the stack and set up only when the
  key is on.
- G12: per `CvGame::update` the scope's `DangerFirstBegin/End` (a depth counter, the window test, one interlocked store);
  per `AddFogDanger` one `ItemOn`; per path request on the core finder the request guard reads the key; per danger hook
  and per plot, player and team scope the key is read (enter/exit only when on).
- G18: one `ItemOn` per `UpdateVisibility` and one null test per border call.

## 6. Independent review (read only, 2026-12-16 21:0x) and risks

A reviewer that formed its own reading of the stock functions (its own Python model of range-1
`ChangeKnownAdjacentSight` against the kernel: 40,000 sources, 0 mismatches; two broken kernels mismatched) found no
reachable case where a key-on game or a verify-mode game differs from stock's. Findings:

- **R1 (G12, inferred risk, fixed in `a94bcd9e7`):** only `PlotScope` blocked the first reach while a setter is
  mid-change; `PlayerScope` and `TeamScope` (for example `CvTeam::setHasTech` around `processTech`, `processPolicies`)
  only bumped the stamp at each end, so a reach kept and hit inside one at the same stamp could be stale. No danger
  update inside such a scope was found, but none was ruled out. Both scopes now make the same enter/exit pair.
- **R3 (G12, assumption):** a kept reach equals a fresh search only with ticket 4813's finder fix (speedup-danger.md
  8.6). Checked: it is in the pin `cd49e5a20`, `CvTwoLayerPathFinder::CommonNeighborIsPassable` calls
  `UpdateNodeCacheData` on the common neighbour first (`CvAStar.cpp` 4287-4291) `[C]`.
- **R2 (no effect):** a refused lookup skips three steps of the package's own `bPartial` path (taking the core lock,
  `bDg7Valid = false`, `t_iDepth`); none changes what the game sees.
- **R4 (style):** C1's `Guard()` also passes on the game core's thread outside `CvGame::update` (C1's
  `IsGameCoreUpdate`), not only "the update" as the headers say. No effect on these items.
- **R5 (style, fixed):** the `threat_roster` comment.

Other risks `[I]`:
- G18 is taken only in Vox Populi games with at least 1024 owned plots, 1024 plots revealed to the team and 1024
  sources (the build's thresholds); the D24 arms lower them with `VP64_MT_AI_C7A_SIGHT_MIN=1` so the small games run
  it. `PLOT_VISIBILITY_RANGE` other than 1 turns it off.
- G12's first reach acts only between a load (or a process start) and the next `TurnStart`; its gain may not be
  measurable on a 20-turn series.
- G12's equality rests on the danger package's hook set being complete for every input of the danger search (the
  package's own proof, speedup-danger.md); a hook the package misses would show in the package first.

## 7. Traps met (2026-12-16) `[L]`

- A fork clone made with `git clone --shared` of the owner's clone and then pointed at VP64 knows only the owner's
  clone's remote refs: `fork_identity.py check` then counts the pin's whole older history (35 commits under the owner's
  old identity, rewritten on VP64 under D356) as new and refuses. `git fetch origin <the base branch>` (here
  `mt-ai-c1`) from VP64 first; the check is then clean. About 3 minutes.
- linecheck55 wants `#line N` right after an `#else` too (C7b's trap); the worker template did not show it (2 minutes).
- A full clone of the fork from GitHub is 5.0 GB and took 45 min (2026-12-18, 18:41 to 19:26); git writes nothing to a log file
  while it runs (no terminal): look at the size of `.git/objects/pack/tmp_pack_*`. Start it first and work offline beside it.
- A `#line` number at the end of a package block goes stale without a conflict when the file above it changes: run linecheck after
  every move to a new base (section 0a).
- The worker hand-backs reached the MC's session as well as the lead's.

## 8. The desk plan on `f3ecf56a4` (2026-12-18)

**Since 19:58 the script runs the lean branch** and writes to `C:/c5-64bit-work/5638b/lean/`; first a GAP with all its steps (`GAP fast
unit huge`, about 5 min) builds that DLL. `C7A_BRANCH=mt-ai-c7a-b10c C7A_OUT=.` (and that branch checked out) gives the full child again.

One script does all of it: `server/evidence/5638/desk2_5638.sh`. `check` is offline: every input by hash, the lock, the clone's
state, the disk and the desk; it said READY on 2026-12-18 at 19:30. Every place posts its own START and END.

| Place | Command | What must show | Length |
|---|---|---|---|
| GAP, **done 2026-12-18 19:37 to 19:39** (START #48909, rc 0) | `bn_5638.sh desk2_5638.sh GAP` | fast build rc 0; three Tiny games 0 -> 60 (off, on with 16 lanes, verify): same summary and `stats.db`, 0 mismatches | 2.5 min (build 117 s, games 31 s) `[L]` |
| SLOT, part 1 | `bn_5638.sh desk2_5638.sh SLOT t200 off l16 verify` | t200 (H551-T200 200 -> 205, the oldpc series' game): identical, and which sites it reaches; D24 PASS per arm, refused 0, mismatches 0 | about 3 + 30 min `[I]` (HUGE_0350 350 -> 358 took 42 s on a fast DLL in 5757) |
| SLOT, part 2 | `bn_5638.sh desk2_5638.sh SLOT l1 sgt dgr` | the same | about 30 min `[I]` |
| LTO | `bn_5638.sh desk2_5638.sh LTO` | release-pgo rc 0 with `vp64-f3ecf56a4.profdata` | about 9 min (505 s on 12-17, 333 s in 5637); for oldpc only, its own entry |
| GAP huge, **done 2026-12-18 19:50 to 19:52** (START #48949, rc 0) | `bn_5638.sh desk2_5638.sh GAP huge` | section 8a | 95 s `[L]` |
| oldpc | `tb5638.py arms c7a --dll <rel DLL>`, `tb5638.py inputs c7a --save <H551-T200>`, commit, push, `grant_5638.sh <grant> <previous> <since> <minutes>` | three arms (off, all, sgt), twelve rounds, off and all IDENTICAL, quiet; why not six arms: section 8a | about 41 min of games (36 runs at 68 s, 5637's 24 runs took 1,627 s), about 60 with the copies; MC-B's TB_GRANT |

- **What the GAP showed `[L]`** (DLL `0935303d`, 13,979,136 B, fast; `server/evidence/5638/gap-2026-12-18.txt`): final summary
  `e6e156b0` and 14,705 `stats.db` rows identical with the keys off, on (16 lanes) and in verify mode. Fog ring: 63,960 plots
  answered, 63,960 compared, 0 mismatches. Sight pass: 452 passes, 11,720 border calls answered, 11,720 compared, 0 mismatches, 0
  fallbacks. **Not reached: G11 (0 calls: no war asked for threatened cities) and G12's first reach (14 updates opened, no kept
  reach used).** A PASS of such a game says nothing about these two. So the step
  `huge` was added and has run since (8a); the script prints "NOT REACHED" for each site where verify mode compared nothing.
  Read that line before calling a game a proof.
- D24 takes the FAST DLL: an identity answer does not need the optimised link, so no LTO place comes before it. The other side is
  the pin's own x86 release DLL `bbc7757e`, so each arm compares a key with the code without it; `off` shows the same DLL with
  its keys off. An arm took 15 to 17 min with one host at a time (5637, 5639: release DLLs); `C5_D24_JOBS` is 2 here, 5757's
  setting (tiny, standard and huge in 1,106 s).
- The scripts of 2026-12-16 pointed at two folders that are gone (`0986/arms/pin/bin`, `5423/in/bin`): the server and its
  libraries are now copies in `C:/c5-64bit-work/5638b/in` (`VP64Server.exe` `01a5ccaf`, 5757's).

### 8a. A late huge game reaches every site (2026-12-18 19:50 to 19:52), and what that says about the gain

GAP huge, START #48949, rc 0, DLL `0935303d` (fast), HUGE_0350 350 -> 355, 8 lanes, the build's own thresholds;
`server/evidence/5638/gap-huge-2026-12-18.txt` `[L]`. Final summary `30d05abc` and `stats.db` identical with the keys off, on and in
verify mode.

| Site | With the keys on, 5 turns | Verify mode: compared / mismatches |
|---|---|---|
| G11 `threat_roster` | 343 calls; 429 cities needed the full count (the others are settled by stock's own first tests) | 4,551 / 0; ring plots 25,740 / 0 |
| G12 first reach `danger_first` | 30 updates; 486 searches answered from the book, all before turn 351 starts | 486 / 0 |
| G12 fog ring `danger_fog` | 14,454 calls; 305,107 plots | 305,107 / 0 |
| G18 `sight_apply` | 41 passes in 146 updates; 116,023 border calls; 0 fallbacks | 116,023 / 0 |

So the equality of all four is now seen live, not only argued. Size of the work they can save:

- **G11: next to nothing.** 429 full counts in five turns that take about 27 s on this DLL. Stock's count walks 60 plots; at a
  generous 20 us each `[I]` all of them together are under 10 ms, 0.03 % of the turns, and the roster saves only a part of that.
  The call sits behind `IsPhonyWar` and `CountNumDangerousMajorsAtWarWith` and only for a pair at war, so no ordinary game makes it
  frequent `[C]`.
- **G12 first reach: once per load.** It acts only until the first `TurnStart` after a load; every later turn the danger package's
  own cache does the work. 486 searches of some 0.1 to 0.5 ms `[I]` are 0.05 to 0.25 s of the first turn after a load, never of
  another one. **The oldpc series cannot see it at all:** its timed turns start after that `TurnStart` `[C]`.
- **G12 fog ring and G18** are the two with many calls every turn. G18 replaces about 23,000 calls a turn of 19 plots each.
- **Lanes:** 116,023 calls in 41 passes are 2,830 sources a pass on average, below the 4,096 from which the pass uses the executor:
  on such maps G18 is mostly a serial shortcut, so an arm with one lane (`sg1`) would measure the same code.

**What the oldpc series can resolve, said before it runs** `[I from 5637's and 5639's series on the same save: sd 0.011 to 0.039 s on
3.17 s, typically 0.018]`: with 6 runs an arm the 95 % interval of a difference is about +- 0.023 s (0.7 %); with 12 runs about
+- 0.015 s (0.5 %), and a true difference is found with 80 % power only from about 0.022 s (0.7 %). PERFORMANCE.md asks for 12 runs an
arm for a claim under 1 %. So the series is now **three arms (off, all, sgt) in twelve rounds**, the same 36 runs and the same
hour as six arms in six rounds: `sgt` answers G18 alone, `all` minus `sgt` the fog ring (G11 is far below the resolution and the first
reach outside the timed turns). A result inside these bounds is "not shown", not "equal".

**The reading, fixed before the run: section 8b.**

**Trap `[L]`:** `desk_slots.py --desk-override` clears the cap of plain GAPs as well; `--max-plain 2` beside it has no effect. Count the
open places yourself.

### 8b. The oldpc series: the judging rule, written before the job runs (2026-12-18 22:20) `[C]`

**The series.** One release-pgo DLL of the lean branch in one bin folder; headless server, no test copy of the game is touched (the job
brings its own VP 5.5.1 data, 5381's, checked by digest; a fourth arm `pin` was added before the run, see the end of this section). Save H551-T200 (`3229379c`), timed turns 201 to 220, AI logging off.
Arms: `off`; `all` (fog ring and G18); `sgt` (G18); all with 8 lanes, differing only in the two keys. Twelve rounds, each arm once a
round, the order rotated: `off all sgt`, `all sgt off`, `sgt off all`, four times each. 36 runs of about 68 s, about 42 min; hard end
of the job 75 min. The unit is the run (mean s/turn of 20 turns).

**The order of reading** (`server/evidence/5638/judge_5638.py`, self-test OK):
1. *Games first.* `statscmp` of round 1, off against all and off against sgt. Any difference is a stop, no time is read.
2. *Rounds out, before a time is read* (`judge_5638.py rounds`, which prints none): a round goes out whole when one of its runs failed or is
   flagged by `windowcheck.py` (the machine's CPU over the whole run more than 0.15 core above the series' lower quartile). The
   result is committed before step 3. The runner's own 30 s windows (`undisturbed`) do not decide: one that lasted over 45 s gives false load
   (5664, [mt-ai-c10.md](mt-ai-c10.md) 5.2.3); they are reported.
3. *The numbers* (`judge_5638.py verdict`), Welch 95 %, with every round and with the rounds kept. **GAIN**: both intervals wholly below 0.
   **HARM**: both wholly above. **NOT SHOWN**: both contain 0. The two readings differ, or fewer than 8 rounds are kept: **OPEN**.
   Pairs: sgt - off = G18; all - off = both; all - sgt = the fog ring.

**What the series can resolve:** +- 0.5 % with twelve rounds, +- 0.6 % with eight; a true gain of 0.7 % is found with 80 % power.

**What follows from each verdict.** GAIN, and the arm's counters explain its size: the item is proposed for the pin, its key off by
default. NOT SHOWN: the item may still save something below 0.5 %, but then it gets G11's question, and with 480 added lines (G18) or 167
(fog ring) to carry the proposal is to leave it out. HARM: out. OPEN: said as OPEN, no proposal from it, no repeat without MC-B's word.
Grade A only when the job ran alone and at least 8 rounds are kept.

**One weakness, known beforehand:** G18's jobs may run on other threads, so an arm's own work can raise the machine's CPU and look like
foreign load. If flags fall on `all` and `sgt` with no foreign process named, that is said; the rule is not changed for it.

**A limit found in the LTO's log, added before the run (2026-12-18 23:25)** `[L]`: the pin's profile does not fit four functions any more,
because the hooks change them: `AddFogDanger`, `UpdateVisibility`, `UpdateVisibilityFromBorders` and `CvGame::update` (58 more are new).
They are optimised without a profile in all three arms, `off` included, and the first three are the very loops the items replace. So
`off` may be slower than the pin, and **a GAIN here is a gain over the same DLL with its keys off, not over the pin's release DLL.** If there is a
GAIN, the next step before a proposal is either a profile trained with the hooks in or one more arm with the pin's own release DLL.

**The fourth arm, added before the run (2026-12-18 23:32, MC-B's order)** `[C]`. `pin` = the release-pgo DLL of the pin `f3ecf56a4` itself
(`F:/c5-64bit-work/keep/pin-f3ecf56a4-release-pgo`, SHA-256 `4d9ff7cd...`, 0 of 30,179 functions unmatched,
[upstream-dll-takes.md](../03-dll-engine-boundary/upstream-dll-takes.md) 43.6) in a second bin folder; the server (`01a5ccaf`, the one D24 of
43 ran with this DLL) and the three libraries are the same files. What this replaces above:
- *Order:* `off all sgt pin`, `all sgt pin off`, `sgt pin off all`, `pin off all sgt`, three times: twelve rounds, 48 runs, each arm three times in each place.
- *Length:* about 55 to 65 min with the copies; hard end of the job 95 min.
- *Games first:* `statscmp` of round 1, off against all, off against sgt and **off against pin**. Any difference is a stop.
- *Rounds out:* a round goes out whole when one of its **four** runs failed, is missing or is flagged. At least 8 rounds kept, as before.
- *One more pair:* **off - pin** = this child (C1's frame, the lean C7a, the four functions without a profile) with its keys off, against what players have
  now; the same words and limits. **HARM there means the child costs every player something with its keys off**: then no item is proposed before that is
  repaired (a profile trained with the hooks in), whatever the other pairs say. NOT SHOWN: the cost is below about 0.5 %.
  GAIN: no explanation is known beforehand (another code layout), so it is not claimed as one.
- *One thing `pin` does not do:* the other three arms rewrite a counters file of a few lines at most once a second (`VP64_MT_AI_C7A_DIR`); the pin's DLL has no
  such code. I put that below 0.1 % `[I]`; it counts against `off`, and players never have it (the variable is not set).
- What a key gives over the pin is (item - off) + (off - pin); it is reported only as these two numbers.

### 8c. The SLOT on the lean branch (2026-12-18 21:50 to 23:10, START #49163) `[L]`

Fast DLL `1a398d81`; `server/evidence/5638/slot-lean-2026-12-18.txt`. No turn times were measured.

| Step | Result |
|---|---|
| t200: H551-T200 200 -> 205 (oldpc's game) | off, on and verify identical (`6c6b291b`); in five turns 323,620 fog plots and 108,926 border calls in 62 passes, 0 mismatches. So the oldpc series reaches both items in every turn |
| D24 off | PASS: writer, behaviour and cross-load for tiny and standard, 0 refused lines |
| D24 l16: both keys, 16 lanes, thresholds 1 | PASS, the same |
| D24 verify: both keys, 8 lanes | PASS; compared 4,428,093 fog plots and 1,983,119 border calls, 0 mismatches, 0 fallbacks |
| D24 l1: both keys, 1 lane | PASS; the same counts as verify |
| D24 sgt alone, dgr alone | **owed**: left out because an arm took 13 to 25 min beside other games, not 10 |

**Trap:** the counters file is named by the process id. In arm l16 Windows gave id 37232 to two of the 24 servers, and the later one
overwrote the counters of `standard/x64-direct`: 23 files and a third fewer calls. The other 23 files equal verify's one by one, and the
`server: pid` lines of the server logs show the pair. Compare sums only when the number of files is right.

### 8d. The oldpc series: everything the next worker needs (2026-12-18 23:25)

All ready, nothing submitted. Run from a worktree on `task-5638-d`; the queue address stays `lead-5638` (the scripts post under it).

| What | Value |
|---|---|
| DLL | lean branch `ff2f4162f`, release-pgo, SHA-256 `153dbcfe4bf5275baaca319afb19514c2eb40f0b870a3f48915884ee752a094e`, 17,355,264 B (LTO #49336, 494 s, rc 0, 0 errors, 0 unresolved, narrowing 0 new, 62 of 30,179 functions unmatched, repeatability OK); `C:/c5-64bit-work/5638b/lean/rel/` |
| The arm's folder | `C:/c5-64bit-work/5638b/arms/c7a/bin` (arms off, all, sgt): that DLL, server `01a5ccaf`, database library `0e2592b9`, localization `946173c3`, Lua `30724d6d` |
| Arm `pin`'s folder (added 23:32, 8b's end) | `C:/c5-64bit-work/5638b/arms/pin/bin`: the pin's release-pgo DLL `4d9ff7cdb6f8e18b8cd34118c5c05efc0f093590d7c9809c84b397c02aca68bd`, the other four files the same |
| Save | `C:/c5-64bit-work/5638b/in/saves/H551-T200.Civ5Save`, `3229379c...` |
| Data | 5381's VP 5.5.1 test data: two databases and the game folder, 7,095 files, digest `c706a197`; copied with the job. **No test copy of the game on oldpc is used or touched** (headless server only) |
| Every hash | `server/evidence/5638/inputs.json`; the submitter checks them again and refuses a difference |
| Job | `job5638.py --save H551-T200.Civ5Save --arms off,all,sgt,pin --runs 12 --compares "off,all;off,sgt;off,pin"`; a dry run of the submit passed |
| Order | `off all sgt pin`, `all sgt pin off`, `sgt pin off all`, `pin off all sgt`, three times |
| Length | 48 runs of about 68 s = about 55 min, up to 65 with the copies; hard end 95 min (`tb5638.py`, the job's timeout) |
| Load | `windowcheck.py` through `judge_5638.py rounds`; the runner's windows are reported only (8b) |
| While it runs (added 2026-12-19) | no contact with the machine: no `tb.py wait`, status, logs or fetch before the planned end (8e, [quiet-testbed.md](../06-tooling-and-workflows/quiet-testbed.md) 47) |
| A round is void | when one of its four runs failed, is missing or is flagged (8b step 2); whole rounds only |
| Judging rule | 8b and `judge_5638.py`, commit `2230b3f42`; the limit above was added later, also before the run |

**Steps.** (1) `ticketq.py post` READY FOR THE GRANT on 5638, wait for MC-B's TB_GRANT. (2) `bash server/evidence/5638/grant_5638.sh <grant entry>
<name of the grant before> <entry id to look from> <minutes to wait>`: it waits for that GRANT END, posts GRANT START with the hashes, and
`oldpc_go.sh` looks for a viewer, RTSS, a busy runner and 6 GB of free commit, pushes the branch and submits. If the earlier grant has already ended, call
`bash server/evidence/5638/oldpc_go.sh <grant entry> "5638 C7a grade" 65 -- --save H551-T200.Civ5Save --arms off,all,sgt,pin --runs 12 --compares "off,all;off,sgt;off,pin"`
and post GRANT START yourself. Nothing uncommitted under `server/evidence/5638`. (3) `bash server/evidence/5638/analyze_5638.sh <job id>` fetches, shows the three game comparisons and
which rounds go out, and shows no turn time. Commit. (4) The `judge_5638.py verdict` line it prints. Do not open the job's log, `analyze.txt` or
`series.json` before that commit. (5) GRANT END on 0136 and 5638 as soon as the job is fetched; table, verdict and why into section 4 and 8b.

**Owed after it:** D24 with `sgt` alone and `dgr` alone (`desk2_5638.sh SLOT sgt dgr`, about 25 to 50 min) before a proposal that ships one key without the other.

### 8e. The oldpc series: result (2026-12-18 23:45 to 2026-12-19 00:41, TB_GRANT #49389) `[L]`

Job `20261218-234309-6b74`, branch `task-5638-d` `b595c6578`, DLLs `153dbcfe` (off, all, sgt) and `4d9ff7cd` (pin), server `01a5ccaf`, save H551-T200,
turns 201 to 220, AI logging off, 48 runs in twelve rounds, all passed. Evidence `server/evidence/5638/oldpc-6b74/`; the rounds that go out were
committed (`0cfa242e1`) before a turn time was read. **Grade B** (8b asks for eight kept rounds for A).

1. *Games:* `stats.db` of off against all, off against sgt and off against pin identical, 15 tables, 217,628 rows each.
2. *Rounds out:* 1, 2, 3, 5, 7 and 9, six of twelve. Kept: 4, 6, 8, 10, 11, 12.
3. *The numbers* (s/turn; Welch 95 %):

| Arm | every round, n 12 | rounds kept, n 6 |
|---|---|---|
| off | 3.1863 (sd 0.0422) | 3.1643 (0.0215) |
| all | 3.1678 (0.0283) | 3.1550 (0.0281) |
| sgt | 3.1825 (0.0262) | 3.1717 (0.0158) |
| pin | 3.1796 (0.0446) | 3.1560 (0.0215) |

| Pair | every round | rounds kept | Verdict by 8b |
|---|---|---|---|
| sgt - off (G18) | -0.12 % (-1.08 .. +0.84) | +0.23 % (-0.54 .. +1.01) | **OPEN** |
| all - off (both) | -0.58 % (-1.56 .. +0.40) | -0.29 % (-1.33 .. +0.74) | **OPEN** |
| all - sgt (fog ring) | -0.46 % (-1.19 .. +0.27) | -0.53 % (-1.51 .. +0.45) | **OPEN** |
| off - pin (the child, keys off) | +0.21 % (-0.95 .. +1.37) | +0.26 % (-0.63 .. +1.15) | **OPEN** |

OPEN because six rounds are kept and eight are needed. All eight intervals contain 0.

**What the items did** (counters, the same in every run of an arm): the fog ring answered 97,459 plots a turn in 4,520 calls; G18 took
26,061 border calls a turn and ran 13.6 of 38.7 passes a turn on the lanes; 0 fallbacks. `off` made no call. So both worked in every turn.
**Why the time did not visibly move** `[arithmetic on these counts; the cost per call was not measured]`: to save the 0.7 % (22 ms a turn) that
twelve clean rounds can find, the fog ring would have to save 0.23 us on each plot, or G18 0.84 us on each border call. There was no profile, so it is
not known how near they come; nothing here shows that they do.

**Not proven:** that the items save nothing; that the child costs nothing with its keys off (a cost of up to about 1.4 % fits the data of every round);
anything on another save, with AI logging on, with one lane, or in a windowed game. D24 with one key alone is still owed. The four functions without a
profile are still without one.

**Why half the rounds were lost: two loads that are ours, not a neighbour's** (`polls_5638.py`, `oldpc-6b74/polls.txt`, `windows.tsv`):
- *My own waiting.* `tb.py wait` asks the machine every 10 s; each question starts an ssh session, PowerShell and Python there. While it asked (23:45 to
  00:16:38, and again from 00:38:45) the 30 s windows show 0.19 core outside the job (median), in the 20 minutes without contact 0.07; the share of
  processes too short to be named fell from 0.082 to 0.005 core. So the first seven rounds ran on a noisier machine than the rest, and the rest set the level
  they were judged against: five of the six rounds that went out (1, 2, 3, 5, 7) lie in that time.
- *My two fetches.* The wait ended just before 00:16:38 on one ssh timeout; my script then fetched the unfinished job (until 00:16:53), and I fetched it once more at about 00:17:01, both during
  round 7's `off` run, which is flagged at +0.17 core. I saw that list of disturbed rounds (no turn time) while the job ran; nothing was changed for it.
- *The runner's own clean-up.* Every 30 min the runner prunes old jobs, also during a quiet job. At 23:52:33 (79 s) and 00:22:34 (127 s) it took
  0.8 core instead of 0.2 and stopped sampling: the two slowest runs of the series, pin in round 2 (+4.1 %) and off in round 9 (+3.7 %), and all in round 9.

The disturbances did not fall evenly on the arms (flagged: sgt 4, off 2, pin 2, all 1), so the differences of "every round" are not clean either.

**What I recommend:** do not repeat it as it is. If the question is worth another hour of oldpc, first hold the runner's prune during quiet jobs and leave the
machine alone while the job runs; then the same job can be submitted again unchanged. What it would mainly answer is off - pin. For the two items the
expected saving is at or below what twelve rounds can find, so by 8b's own words (480 and 167 lines to carry) the likely end is to leave them out.

## 9. Scripts

**Since 2026-12-18** (the older list below names scripts that `desk2_5638.sh` replaced; they are in the history at `ac30bd0e0`):
`desk2_5638.sh check|GAP|SLOT|LTO`, `bn_5638.sh`, `deskwait_5638.sh`, `under_5638.sh`, `privacy_5638.sh`, `tb5638.py`, `job5638.py`,
`grant_5638.sh`, `oldpc_go.sh` (no PowerShell any more; also refuses while a viewer is connected), `analyze_5638.sh`,
`counters_5638.py`; `range-diff-f3ecf56a4.txt`, `under-f3ecf56a4.txt`.

`server/evidence/5638/` (own code, C7b's scripts adapted, run from the worktree root): `build_5638.sh fast|rel`,
`gap_5638.sh`, `lto_5638.sh`, `bn_5638.sh`, `deskwait_5638.sh`; `d24_5638.sh inputs|run` (arms `l1`, `l16`,
`verify`: the three keys on with 1 and 16 lanes, and verify with 8); `privacy_5638.sh`, `push_5638.sh`; `tb5638.py`,
`job5638.py` (oldpc arms `off`, `all`, `thr`, `dgr`, `sgt`, `sg1` = G18 with one lane; every arm `VP64_AI_WORKER_THREADS`
8 except `sg1`), `grant_5638.sh`, `oldpc_go.sh`, `analyze_5638.sh`, `counters_5638.py`. Single-unit compiles use
`server/evidence/5639/tucheck.py`.
