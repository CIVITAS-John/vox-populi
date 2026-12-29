# Upstream #13947: a message box at every load, and what the server should do with it (ticket 5995, step 1)

2026-12-23, account B, reading only: no code, no build, no game run. Read at: upstream PR #13947 ("various small fixes", author
ilteroi, OPEN, no comments or reviews at about 05:20 EST), head `3f40130f6`, base upstream master `3778fc6c8`; our pins x64
`90095357a` (`Release-5.5-217-g90095357a7`) and i0 `09b8bcc35` (`deps/dll.lock`, `deps/i0.lock`); our tree `48e563769`.
Line numbers are the PR head's unless a pin is named. `[C]` = read in source.

## 1. Result

- **The box as written appears at every load, not only for another DLL build** [C]. The new block is not inside the version
  comparison; its only condition is that neither version string is one of two "Unknown" texts. A save made and loaded by the same
  DLL gets "Savegame version mismatch!" with the same string twice. The ticket's "when a save's DLL version differs" was wrong.
- **It is the only box on the load path that ignores the DLL's own switch for error boxes** [C]. Our x64 DLL is built with
  `VP_OUT_OF_PROCESS`, which turns that switch (`AreErrorPopupsSuppressed()`) on for good; every other box there asks it.
- **It would not wait for ever, but 10 minutes, and then end the game** [C]: a call from the proxy waits at most 600 s
  (`clientCallTimeoutMs`), then stage `server-no-answer` writes the report and the popup.
- **It is invisible only under the test guard** [C]. `srv_guard` works with `CIVBG_GUARD=1`, which the harness sets. A player's
  server has no guard: the player would get a real box, owned by `server.exe`, over a game that stands still.
- **Recommendation: way B of section 5.** The DLL side asks the switch, so the server never shows the box and goes on loading, and the
  server writes one LOUD line with both versions. That is what our builds do today. No question to the player.
- **The plot list does not change the save's byte form, and the city list order changes no decision** [C]. The save break to plan for is another
  change, already in upstream master: #13690 (ticket 5143) refuses **every save made before it**.

## 2. What our pin would take, and when (a)

| Part | Where | Taken? |
| --- | --- | --- |
| 1. the box | `CvGame::Read`, `CvGame.cpp` 11082-11117 | only changed as in section 5 |
| 2. city list by ID; builder maps by plot index | `CvCityManager.cpp`, `CvBuilderTaskingAI.cpp` | yes, with the release |
| 3. plot list in order of ownership | `CvCity.cpp/.h`, users in the AI and Lua | yes, with the release |
| also in the PR: tighter path-finder estimate for ships and aircraft, a lower AI price for open borders without own units near | `CvAStar.cpp`, `CvDealAI.cpp` | yes, with the release; both change game results |

**When:** with the rebuild on the first VP release that contains it (the layered stack, D429: upstream's commits come as they are; our
changes to them are a layer above). Not into a 5.5 or 5.5.1 hotfix: parts 3 and the path-finder change game results, and nothing here fixes
a fault of ours. Taking the PR alone earlier needs the owner's word: the author is not on the trusted list (D358).
The path-finder part changes the signature of the estimate function (`CvAHeuristic`, an 8th parameter), so our carried
path-finder changes meet it and must re-earn their place (D429, section 10 of the stack note).

## 3. The box (b)

**Call site** [C]. `CvGame::Read(FDataStream&)`, after the save version, the 16-byte data hash, the version string and the major-count
field, before `Serialize`. `MessageBoxA(NULL, ..., "Savegame Version Mismatch", MB_OKCANCEL | MB_ICONWARNING | MB_SYSTEMMODAL |
MB_SETFOREGROUND)`.

**Thread.** The one that serves `ICvGame1::Read`: in the server the service thread of the calling channel, while the EXE's
thread waits for the answer; in the 32-bit DLL the EXE's own loading thread. In the headless server the thread of phase `load`.

**Condition** [C]. Shown unless the save's or the DLL's string is exactly `Unknown - Git Not Found` or `Unknown - Not Git Repo`. The
strings are compared only for a log line above it (an `if` without braces). Upstream's present `update_commit_id.bat` writes neither text
any more (`No-Git unknown Source`, `No-Tag <hash> ...`), so in practice nothing is exempt.

**Which of our saves meet it: all**, at every load: autosaves, reloads, test saves, benchmark loads.

**If upstream adds the missing comparison** the question becomes how often our string changes. `tools/x64-dll/build.py`
`version_string`: `<git describe>[+m43][+vp64-<release>] <Clean|Dirty|Copy>` [C]. The describe holds the commit count and hash, so it changes with
**every pin**, and since ticket 5829 the release mark changes with **every release and hotfix**, even on one pin. The 22 and 43 builds, the
x64 and the 32-bit DLL, a stock VP and a VP64 save all differ too. So each hotfix would warn about every older save, while D239 promises that those
saves load. The text ("may crash or cause corruption") would be false for our players.

**After each answer:**

| Answer | 32-bit DLL in the EXE | our server |
| --- | --- | --- |
| OK | goes on; the same as today | goes on; the same as today |
| Cancel ("Exit to desktop"), or the box cannot be shown (`MessageBoxA` returns 0) | `throw std::runtime_error`. No clean exit: an uncaught exception from a save read ended in VP's "Game Crash" box, `0xe06d7363`, blaming memory (seen for another read, [L] 2026-11-22, `save-mod-mismatch.md` 3); the same here is `[I]` | remote: `srv_rt.cpp` `OnCall` catches it (ticket 5134), `SaveReadThrew` ends the server with exit 2 and the player gets a failure report for his own choice [C]. Headless: exit 2, `exception in phase load` [C] |
| none | waits for ever | the proxy ends the wait after 600 s: `server-no-answer`, report, popup, end of the game [C]. Headless: until the harness's own limit |

**In multiplayer** a joining player's DLL reads the host's game by the same function (`release-builds.md`, `[I]`), so every joiner
would get the box, also with the same build, while the session waits. Upstream's rule for its assertion box forbids exactly that ("a modal
MessageBox on one machine would stall the whole session", `CvGameCoreUtils.cpp`).

**What a player would see from the server** `[I]`: a topmost box of another process. Windows may refuse it the foreground, and it may
stand behind an exclusive full-screen game. Test runs without the guard would put it on the workstation's screen.

## 4. Other boxes on the same path (c)

| Box | Asks the switch? | In our server |
| --- | --- | --- |
| failed ASSERT, `CvAssertDlg` (`CvGameCoreUtils.cpp`) | yes | off; logged in `CvAssert.log`, goes on |
| failed PRECONDITION, `CvPreconditionDlg` | yes | off; stage `dll-fatal` (`error-report-exe-crash.md` 9) |
| "Game Crash" of the crash filter (`CvGlobals.cpp`) | yes | off; `crashes.log` and dump |
| **major-count refusal**, `ReportMajorCivCountMismatch` (`CvGlobals.cpp` 2459; #13690, in master, not in our pins) | yes | box off, **but then `TerminateProcess(..., 1)`**: the server vanishes with exit 1, no reason in its record, and the player reads only "server-death" |
| the same at a network join (`CvDllNetInitInfo.cpp` 230) | yes | box off, the join is refused without a word to the player |
| #13947's box | **no** | shown |

**The refusal matters more than the box.** It also fires for a save **without** the field, that is every save of VP 5.5.1 and older and
every VP64 save so far (field absent = count unknown = refused) [C; `Release-5.5.1` and our pins hold no `SAVE_MAJOR_CIVS_TAG`]. It comes before the box, so with
both changes an old save never reaches the box. Our check for the other variant (`srv_remote_savevariant.cpp`) does not cover it: for a save of the
right count it answers "loads", and the DLL then ends the server. Ticket 5143 must bring the player's words for it: the hook already reads
the start of the body before the DLL does, and can refuse by name there.

## 5. The design (d)

| | A. the EXE asks | **B. documented default, DLL switch (recommended)** | C. the DLL asks through our interface |
| --- | --- | --- | --- |
| How | the server's hook on `ICvGame1::Read` already reads the version string before the DLL; it sends it back, the proxy shows a box in the EXE's process and returns the answer | the DLL's new block runs only `if (!AreErrorPopupsSuppressed())` **and** when the strings differ; the server's hook writes one LOUD line: the save's version, the DLL's, "loading on" | a new callback from DLL to engine that the proxy serves |
| Cost | about 1 day: a wire message, a box in the proxy, a clean end for Cancel, texts, tests | about 2 h with its test | A's cost, plus a new interface slot the EXE does not have |
| Player | a warning at each hotfix that D239 makes false | nothing new; the line is in the report if the load fails | as A |
| Headless and tests | needs a rule for "nobody can answer", which is B again | no change | as A |
| Multiplayer | a box on one machine holds the session | no change | as A |
| Upstream merges | none in the DLL, but the DLL's own box must still be switched off (B) | one small hunk; falls away if upstream adds the check | largest |

**Why B.**
- D239: a different build of one VP version is not a danger, so there is nothing to ask. A changed layout across versions is
  refused by name (count field, variant check) or ends in a named report (`save-read`, `save-mod-mismatch`, `save-incomplete`).
- D118 holds: no degraded game is started. The load goes on as in every build so far, and a load that fails gives the popup and the report.
- A and C need B's DLL change anyway.
- The switch is the DLL's own rule for a process without windows, so the server needs no code to answer a box.

**The 32-bit DLL (i0)** has the switch off, so there the box is real and the player can answer. Proposed: show it only when the VP version differs,
that is the tag before `-<count>-g<hash>` (`Release-5.5` against `Release-5.6`), so that a hotfix never warns. Without this the i0 DLL would
warn at every load.

**Open for the MC**
1. B, and the tag rule for i0: yes or no.
2. The missing comparison is a plain slip in an open PR, and its author can mend it in one line. Telling them is the owner's decision (D344).
   If it is mended upstream, only the switch remains ours.

## 6. The city list order and our identity tests (e)

- **City list** [C]. The map's order only sets the order of equally distant cities in each city's "nearby" list. Its one
  reader, `CvPlayerTrade::CanCreateTradeRoute`, returns whether any route exists (`stl-drift-sites.md` P4: decision-neutral). So no identity
  result changes, in either direction; the change removes a trap for later readers.
- **IDs are unique across players** [C]: `TContainer::Add` takes them from the game's one counter. Two cities of one game cannot collide.
- **One thing to check** `[I]`: `~CvCity` now removes its entry **by ID**, not by address. If a game is loaded over a running one and old city
  objects die after new ones are entered, an old city with the same ID would remove the new city's list. `CvGame::reset` empties the map before the
  read; whether every old city is gone by then was not established. Arm 5 of section 8.
- **Builder maps** [C]: they were ordered by plot address, and the plots are one array, so that was already index order
  (`stl-drift-sites.md` P1, P2). No change.
- **What does change results across the pin move:** the plot list order, the path-finder estimate and the open-borders price. So old pin against new pin
  is **not** an identity pair. A/A runs, save and reload, and headless 32 against 64 on the **new** pin stay valid and must be made again there.

## 7. The plot list and save compatibility (f)

- `std::set<int> m_siPlots` becomes `std::vector<int> m_viPlots`. Both are written as a count and then the elements, and read back the same way
  (`FStlContainerSerialization.h`) [C]. **The bytes have the same form and length**; only the order of the elements differs.
- Old save, new DLL: loads; the plots come in index order, because the order of ownership was never saved. New plots are added at the end.
- New save, old DLL: loads; the set sorts them again.
- The network sync variable changes type in the same way, so its form is the same too. Two machines on different builds would still
  play differently; multiplayer requires the same patch anyway.
- So the PR's label "savegame incompatibility" belongs to its warning, **not to this list**. *(Corrects the ticket: "stored in a new form ... breaking saves".)*
  D239 is not touched by the layout. The changed results are the reason to keep it for a version change.
- `City:Plots()` in Lua now returns the plots in order of ownership. A mod that relies on index order would notice.
- Not run: the pair was read, not loaded. Arm 4 below.

## 8. Acceptance test for step 2 (g)

On the pin that holds #13947, x64 and i0 built by the runbook, guard on (`CIVBG_GUARD=1`), test copies of saves only.

1. **The gate, no game.** A check over the pin's DLL sources: every `MessageBox` call stands behind `AreErrorPopupsSuppressed()`. It must fail on the PR as it is
   (negative control) and pass on our pin. It runs at each pin move, so the next such box is found before a build.
   **Built 2026-12-23 (ticket 5996)**: `tools/release/stages/dllgate.py` with the list `tools/release/series/dllgate-listed.tsv`; it also covers process
   ends and the refusal text that 5997's server matches. It runs in `layered.py make` and `check` (a FAIL stops the branch) and as a warning in
   `reearn.py`. PASS on x64 `90095357a` (10 sites: 5 behind the switch, 5 listed). FAIL on `3f40130f6` (the box, `CvGame.cpp:11109`) and on upstream
   master `e0f12cbfb` (#13690's `TerminateProcess`, `CvGame.cpp:11076`) [C]. **Both also hold a second end nobody had named: `StackOverflowHandler`
   (`CvGlobals.cpp:3522`) ends the process itself after its crash report.** Our i0 pin has it too, our x64 pin does not; the pin that takes it needs a word on
   what the server's own crash report does then. The section's way B put on the PR's box takes that box out of the FAIL list. Output:
   `server/evidence/5996/controls.txt`; what the reader understands and what not: the tool's `--help`.
2. **Headless loads.** (a) a save of the same build; (b) a save of another build of the same VP version that holds the count field. Each: exit 0, one AI
   turn played, load time within the usual spread, the LOUD line exactly once in (b) and not in (a), and from `srv_guard`'s counters **no window more than the
   same load on the old pin** (`win_created`, `win_cloaked_create`, `win_cloaked_show`, `win_cloaked_watchdog`).
3. **The test can see the fault.** The same as 2(a) with a DLL that has the PR's block unchanged, headless with a 60 s limit: it must not finish, and the counters must show
   the window. In the remote route with `VPPROXY_TEST_CALL_TIMEOUT_MS=60000`: `server-no-answer`.
4. **Save compatibility.** One save pair across the plot-list change, both ways, on two builds that differ in nothing else: both load, and the city plot sets are equal as sets.
5. **Load over a running game** in one server life where the product does that: a second save of another game; every city has its "nearby" list, no
   assertion from `CvCityManager`.
6. **Remote route.** 2(b) through the EXE on a test instance: the game reaches the map, no `#32770` box in either process.
7. **An old save without the count field** (5.5.1, a VP64 beta): refused with the popup that names the reason, not `server-death`. This is ticket 5143's; both land with the same pin.
8. **i0**, if the tag rule is accepted: no box for a save of the same tag; a box for another tag.

## 9. Not verified

- Nothing was run. The 32-bit result of Cancel, the look of the box over a full-screen game and the multiplayer join are `[I]`.
- The PR is open and may change; read its head again before step 2.

## 10. The rewritten head 8119252e2 (2026-12-23 07:17 EST): every save it writes is unreadable by itself [C]

Read in upstream's source at the PR's head 8119252e2 and at upstream master, 2026-12-23 07:5x EST (impl-5997 first, MC-B and the MC
again; not run):

- **Master** writes the major-civ count field in `CvGame::Write` (after the version string: `kStream << (SAVE_MAJOR_CIVS_TAG | MAX_MAJOR_CIVS)`)
  and reads it in `CvGame::Read` (`kStream >> iSaveMajorCivsField`, then `ReportMajorCivCountMismatch` on a mismatch).
- **The PR's head** keeps the write (`CvGame.cpp` 11183, the only `SAVE_MAJOR_CIVS_TAG` in the file) but its `CvGame::Read` no longer reads the
  field: after the version string it goes straight to the new warning box. So a save written by that DLL is read 4 bytes out of step by the same
  DLL: everything after the header is misread. GitHub's trial merge into master has the same one write and no read. The PR was open, mergeable
  (state CLEAN), not merged at 07:5x EST.
- Consequences if it merges: (a) every new save fails to load or loads corrupt; (b) the 43-civ guard (a save of the other major-civ count
  refused, not misread) is gone with the read; (c) 5997's sign, the DLL's refusal line, never comes. The new box is system-modal, takes the
  foreground, and Cancel throws.
- Nothing of ours is touched until a pin takes it. Telling the PR's author is the owner's decision (D344); nothing was posted.
- 5996's gate does not catch this today: it looks for boxes and process ends, not for a tag written and not read. **Added 2026-12-23 (ticket 6004)**:
  `dllgate.py` compares the header's fields in `CvGame::Write` and `CvGame::Read` in number and order, and FAILs when `CvGame::Read` loses the count check. Head
  8119252e2 FAILs on both (written at `CvGame.cpp:11183`, not read); upstream master `e0f12cbfb` and our pins (0.1b10f, 0.1b10g, x64 and i0) pass both [C].
  **The pin move that takes #13690 (5143) writes its commit into the `at` column of the list's `kept` row**: only then does a tree with nothing left of the check FAIL too.
  Output: `server/evidence/6004/controls.txt`.

- 2026-12-23 13:1x EST: the owner approved; the MC posted the one-point comment on #13947 at head 8119252e2 (write kept at CvGame.cpp line 11183, read removed; saves read 4 bytes out of step): https://github.com/VoxPopuliTeam/Vox-Populi/pull/13947#issuecomment-8003164501 . The 43-civ guard and the system-modal box were left out on purpose.
