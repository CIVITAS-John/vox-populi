# Epic 5628 child C12: the build's Lua, EUI unit flags (P2) and the hidden tech panel (P1) (ticket 5644)

impl-5644, account A, workstation, 2026-12-16 20:38-21:15 EST. Rows P1 and P2 of
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.3 (D420). Source: the third-party build's source copy
`C:/c5-64bit-work/5629/src/` (5629's download, SHA-256 `ef3800a1...`), read as text only. Marks: `[C]` read in source
or computed, `[L]` run (offline, Lua 5.1 through lupa), `[I]` inferred. No game ran (section 4).

## 0. In brief

- **P2 ported, off.** The author's change to EUI's `UnitFlagManager.lua` (and the one line of `PlotHelpManager.lua`) is
  in `tools/installer/vp_own_fixes.py` as two own fixes for **Release-5.5.1**, `eui-unitflags-byid` and
  `eui-plothelp-improvement`, both `'shipped': False`, `'author': 'OberjarlMagnus'`; commit author OberjarlMagnus. The
  edits made on Release-5.5.1's files give the author's files byte for byte `[L: check_source.py]`.
- **The bug P2 fixes** (1): EUI's unit flags keep the unit object they were made for, and the game still sends move,
  action, embark and position events for a unit it has already deleted, before `SerialEventUnitDestroyed` removes the
  flag. The flag handlers then call methods on the deleted unit. That is upstream #13689's bug (our 5496); P2 fixes it
  by looking the unit up by owner and ID at each event, which needs no DLL fix, where #13689's `unit:IsNone()` guard does.
- **D235 does not cover it** `[C]`: D235's always-on guard is the UI draw-list growth (K4, too many flags in view for
  the EXE's buffer). What keeps this bug from crashing the 64-bit server is the server's stale-instance guard (K8, R5),
  which answers nil with a LOUD line; P2 removes the calls at their source, on every DLL.
- **P1 not ported**: the patch already ships a stronger form, our own fix `techpanel-hidden` (5415, beta 8 and 9). The
  build's version defers a strict subset of the refreshes ours defers (2). Its saving is at most ours: 5415's oldpc series,
  317 ms of panel refresh a turn removed, of which 122 ms [107, 136] after the AI phase on the player's wait path; the
  build's form keeps (most of) that 122 ms `[I]`.

## 1. P2: EUI's unit flags

### 1.1 The bug `[C: Release-5.5.1's (3a) VP - EUI Compatibility Files/LUA/UnitFlagManager.lua, blob c46af680...]`

`CreateNewFlag` stores `flag.m_Unit = unit` (line 654) and `FinishMove` stores the carrier object in
`flag.m_TransportUnit` (490). Later handlers call through them without asking whether the unit still exists:

| Function (line) | Reached from | Call on a kept object |
|---|---|---|
| `FinishMove` (476-511) | `UnitMoveQueueChanged`, `SerialEventUnitTeleportedToHex`, `CreateNewFlag` | `flag.m_Unit:GetTransportUnit()`, `:GetPlot()`; the old carrier's `flag.m_TransportUnit:GetOwner()`/`GetID()` and `oldCarrier.m_Unit:GetCargo()` |
| `UpdateFlagType` (517-565) | `UnitActionChanged`, `UnitEmbark`, `SetFlagGarrisoned` (`UnitGarrison`, plot re-layout) | `flag.m_Unit:IsEmbarked()`, `:GetFortifyTurns()` |
| `LocalMachineUnitPositionChanged` handler (900-924) | the engine, while a unit walks | `flag.m_Unit:GetPlot()` |

The game deletes a unit (`CvPlayer::deleteUnit`: death, a settler founding a city, an upgrade, ...) and the interface
events for it can still arrive before `SerialEventUnitDestroyed`. A carrier upgraded with aircraft on board is the worst
case: the cargo's flags keep the OLD carrier object, so their next move event always calls it. What happens then:

- **Stock (VP's own 32-bit DLL, also after "Remove 64bit patch"):** the call reads the freed `CvUnit`
  (`lua-stale-instance.md` 1: nothing marks a Lua instance when its object is deleted): garbage or, rarely, a fault `[I]`.
- **64-bit path, VP 5.4.8 pins:** before ticket 0576 this was the e711 crash class (K8; `Unit.GetTransportUnit` 76,
  `GetPlot` 76, `IsEmbarked` 15, `IsGarrisoned` 14, `GetFortifyTurns` 14 stale calls in 4 huge turns, exactly the calls of
  the table above, `lua-stale-instance.md` 6.2). With the guard the call answers nil and the handler goes on with nil:
  **`UnitFlagManager.lua:531: attempt to compare number with nil`**, the error 0638 saw after founding a city
  (`../03-dll-engine-boundary/upstream-lua-fixes.md` 8.4), is Release-5.4.8's line 531,
  `elseif unit:GetFortifyTurns() > 0 then` `[C]`: the founding settler's flag after its deletion `[I]`.
- **64-bit path, VP 5.5.1 (master-form instances):** the server passes the DLL's invalidated userdata and the DLL raises
  "Invalid instance!", or nil with a LOUD line (`proxy-design.md`, issue 0314 resolver) `[C]`: a Lua error in the handler.
- Upstream's author measured 17 such errors in 40 turns on upstream master (#13689; `installer-notes.md` 30).

A third fault, harmless: `UpdatePlotFlags`' airbase branch (386-394) writes `oldCarrier.CargoBG`, an undefined global,
inside `if flag.m_TransportUnit then`; `flag` there is an airbase flag (`g_AirbaseFlags`), which never gets a
`m_TransportUnit`, so the line is never reached `[C]`. P2 renames it to `carrier`.

### 1.2 The change (OberjarlMagnus's, taken over unchanged) `[C]`

Seven exact edits (`_UNITFLAGS_BYID_*` in `vp_own_fixes.py`): no `flag.m_Unit` any more; the carrier is kept as
`m_CarrierOwner`, `m_CarrierID`; `FinishMove`, `UpdateFlagType` and the position handler look the unit up with
`flag.m_Player:GetUnitByID( ... )` and return when it is nil; the old carrier's cargo count is read through
`oldCarrier.m_Player:GetUnitByID( flag.m_CarrierID )` and skipped when it is gone; `SetFlagParent` tests
`m_CarrierOwner` (0 is true in Lua). `GetUnitByID` of a deleted unit answers nil on every DLL; unit IDs are not given
again soon after a deletion (IDs in the tens of thousands in late games, `lua-stale-instance.md` 6.2) `[I]`.

Files (Release-5.5.1, tag `04dec8a01`): release LF `c46af680...`, installed CRLF `dc1e46fe...`; fixed LF
`946377fe57e6e58caf89ab3403b7c6d9fca0defa2d298107911dfb319c50d0aa`, CRLF
`81544aecd343ab1815c26a2ea8fe162cea0ad89834bebf8d66fc6a81a54d2d49` (49,598 B). Not one of the Modpack Maker's `UI\`
copies (`MODPACK_UI`), so one copy in either form. The file is in `(3a) VP - EUI Compatibility Files`: without EUI it is
not loaded and the installer finds no file to replace ("not installed", 0638's rule); the patch's Lua works with and
without EUI `[C]`.

**Against 5496's `eui-unitflags-gone` (#13689).** Same four sites, other means: #13689 asks `unit:IsNone() or
unit:IsDead()` of the kept object. `IsNone` reads Lua stack index 0 at Release-5.5.1 (`installer-notes.md` 30), so that
guard raises for live units on VP's own 32-bit DLL, the DLL a player has after "Remove 64bit patch" (the placed file
stays, `upstream-lua-fixes.md` 9.2) `[C]`. The x64 0.1b9d pin `cd49e5a20` has the fixed `lIsNone`
(`GetInstance(L, 1, false)`) `[C: GitHub API, 2026-12-16]`, yet 5496's row was still `False` at beta 9's cut
(`release-builds.md`). P2 needs neither. Differences: P2 does not skip a unit that is dead but not yet deleted
(`IsDead`); its flag is updated as in the release. Both change the same lines: `joined()` of the two is refused by
`apply()` `[L: test]`, so at most one ships. **Recommendation for the promotion:** ship P2 in place of 5496's form.

**PlotHelpManager.lua** (`eui-plothelp-improvement`, line 988): `GameInfo.Improvements[ buildImprovementType or -1 ]`
becomes `buildImprovementType and GameInfo.Improvements[ buildImprovementType ]`: the same value (nil for a build
without an improvement), one lookup fewer per such build in the plot tooltip `[L: test]`. Not a bug fix. Fixed LF
`1c1f1c8f...7326`, CRLF `46794ec570d539b6a80f640615cfbe482d57254a613656d8d8dcefe74433a1e4` (51,099 B).

### 1.3 Tests `[L, 2026-12-16 20:5x EST, workstation, plain python, under a minute]`

`tools/installer/tests/test_vp_own_fixes_unitflags_byid.py`, 19/19 (lupa, `C5_VP_CLONE=C:/c5-64bit-work/5381/fork`):
the whole release file and the whole fixed file run under Lua 5.1 on stand-ins for the game (a 4 x 3 map with a city,
two players, military, civilian, aircraft and carrier units; every control call recorded; a deleted unit raises
"Invalid instance!" on any method).
- **Live units, same flags:** 150 random games of 60 events (create 3,202, move 1,005, kill 958, select 970, damage
  945, embark 577, garrison 427, fortify 405, load 330, unload 181; 355 cargo counts above 0 drawn, 1,549 re-parentings
  to the selection): the two files make the same control calls event by event, more than 30,000 compared, no error.
  Negative control: 4 mutations of the fixed file (carrier owner and ID swapped, new carrier looked up by the cargo,
  old carrier's count not updated, flag type from another unit) each caught.
- **Unit already gone:** a late move, teleport, action (the settler case), embark, position event, all five together,
  and a carrier upgrade with two aircraft (cargo events before and after the old carrier's destroy): **the release's
  file fails with "Invalid instance!" in every case (the bug, failing first); the fixed file calls no deleted unit,
  makes no error, and draws exactly what both files draw when no event comes late** (apart from the flag moving to the
  position the game sends); after an upgrade the new carrier's flag shows its 2 aircraft. 80 random events after each
  late case: no error. Negative control: without the `if not unit then return end` of `FinishMove` the fixed file fails.
- Text: the edits are the only change, apply once, compile; the two unit-flag fixes cannot be joined; not shipped, no
  table row; both entries Release-5.5.1 only with the author named.
- `test_vp_own_fixes_unitflags.py` 9/9 and `test_vp_own_fixes.py` OK with the new entries. The table check
  (`vp_lua_fixes.py --check`) refuses on main and on this branch alike on the 5381 clone ("refs/remotes/upstream/pr/13759
  points at abba5fd55c56, not at the pinned head f30d8c82e1ce": the pull request moved) and on the owner's clone (lacks
  `cbf5f4f75`): not this change; the new entries make no row.

### 1.4 Cost on the 64-bit path `[L: the stand-in game; I: per call]`

`server/evidence/5644/calls_count.py` (`calls_count.txt`): game calls per event, release -> fixed: create 20.09 ->
22.10, move 10.49 -> 12.63, load 19.26 -> 20.28, embark and fortify +1.00, garrison +0.48, damage, select, unload and
kill +0.00; over all events +11.3 % (89,674 -> 99,793). The added calls are one `GetUnitByID` per handler and the
carrier's `GetOwner`/`GetID` per move of a cargo unit. The position handler looks up only while the flag has a plot,
which the first moving position event clears, so a walk costs one lookup, not one per frame `[C]`. At about 5 us per
crossing (0917's 26.8 ms for about 5,130 calls, `auto-cycle-pan-cost.md`) that is about 10 us per unit move on the
EXE's main thread `[I]`; not measured live.

### 1.5 Key and default

`'shipped': False` is the key, as for 5496: no installer carries either fix, no table row. A key of `VP64Options.ini`
cannot act on a Lua file placed at install time (`options-file.md` 10.2 R13, MC #38867). To ship (a later step, with
the owner's OK, D169-D173): set `'shipped': True` on `eui-unitflags-byid` (not on 5496's), generate the row with
`vp_lua_fixes.py`, turn `TestNotShipped` round, name OberjarlMagnus in the notice (`notices.py` has no author field for
own fixes yet; `'author'` is in the entry), run the installer suites, and a live check of the installed form (section 4).
5.4.8 gets no row (D410; the 5.4.8 file has the same design, line 531 above).

## 2. P1: the hidden tech panel

`[C]` Release-5.5.1's `(1) Community Patch/Core Files/Overrides/TechPanel.lua` (`5efa5495...`). Ours (`techpanel-hidden`,
5415, shipped): while `ContextPtr:IsHidden()`, a `SerialEventGameDataDirty` only marks a refresh pending; showing the
panel refreshes once. The build's: the same rename (`RefreshTechPanel`) and show-hide handler, but it defers only when
the panel is hidden **and** the active player exists **and** (it is an observer, or not human, or not in its active
turn); else it refreshes at once, hidden or not. It also adds two counters, a global `VP64PanelCounters()` and a
`print` at load.

- Every refresh the build defers, ours defers too (its condition is ours AND more); the converse fails in the human's
  own turn with the panel hidden. So the build's saving is at most ours.
- Ours, measured (`../03-dll-engine-boundary/upstream-lua-fixes.md` 21.3, 5415, oldpc, VP 5.5.1, 12 launches, a
  disturbed series): panel refresh 316.9 ms a turn -> 0 (4.5 refreshes); turn t0..t2 -125.2 ms [-194.1, -56.3]; AI
  phase -3.5 [-66.1, +59.0] (not significant); after the AI, to the 60th frame of the human turn, -121.7 ms
  [-136.1, -107.3]. The build's form keeps the refreshes made once the human's turn is active, which is where that
  last stretch lies `[I: which refreshes fall there was inferred, not recorded, in 5415]`.
- Its stated purpose ("restore the original redraw at human control, including the observer handoff") matches the two
  states where ours can differ from the release (21.2: a left-over icon for a player with no research and no last tech,
  and the observer's right click at a city-state's turn); both are rare and cosmetic, and the build's form still differs
  there whenever the hide spans an AI phase `[I]`.

**Verdict: ours better; P1 not ported.** No key, no measurement series: a series of the build's form against ours could
only show a smaller saving. Section 7 of the inventory gets "ours equal or better" for P1.

## 3. Not verified

- No game ran with either fixed file: the live check (the file laid by an installer on a VP 5.5.1 test copy with
  EUI, AI turns with fighting, Lua.log and server LOUD lines counted, one human-input look at the flags) waits for the
  promotion step; the MC's DESK HOLD had this ticket's SLOT at 44 of 61 on 2026-12-16 21:00 EST.
- The stand-in game models the events, not their real order and timing; which late events a real game sends, and how
  often, is from 0576's counts and #13689's report, not from a run here.
- Whether unit IDs could be given again within one flag's life (an ID lookup would then find another unit) `[I]`.
- The game-call cost (1.4) is counted on the stand-ins, not timed.
- P1: the build's form was not run; its saving relative to ours is reasoned (2), not measured.

## 4. Commands

- The author's files reproduced: `python -I -X utf8 server/evidence/5644/check_source.py <Community-Patch-DLL clone>
  C:/c5-64bit-work/5629/src/VP64-Multithreaded-AI-676ffbfeb-source` (exit 0 equal).
- The test: `C5_VP_CLONE=<clone> python -X utf8 tools/installer/tests/test_vp_own_fixes_unitflags_byid.py -v` (plain
  python, lupa; 3 s).
- Game calls per event: `C5_VP_CLONE=<clone> python -X utf8 server/evidence/5644/calls_count.py` (about 10 s).
