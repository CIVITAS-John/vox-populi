# Upstream DLL pull requests taken into VP64 by fork branch: #13757 and #13754 (ticket 5120)

> **Upstream's name (D378, 2026-12-04; note by ticket 5218).** LoneGazebo/Community-Patch-DLL and
> VoxPopuliTeam/Vox-Populi are one repository: on 2026-12-04 upstream moved to the organization VoxPopuliTeam and was
> renamed. Issue and pull request numbers are kept, so `#13757` here is `VoxPopuliTeam/Vox-Populi#13757`. Every old web
> and git address redirects [L, 2026-12-04 16:06 EST, `server/evidence/5218/urlcheck.txt`: each of 12 old addresses
> (repository, labels, issues, release pages Release-1.2/5.4.8/5.5, tree Release-5.4.8, issues and pulls 13406, 13522,
> 13690, 13695, 13700) answers 200 at its new address; the MC's check of 15:5x found the Release-5.5 page 301 and an
> equal `ls-remote` of Release-5.5]. Research, decision and day logs, tracker logs and evidence keep the old name as
> written; current code, tools, tests and the installer's release table use the new one. What was renamed and what was
> kept on purpose: `server/evidence/5218/README.md`.

Ticket 5120 (p7, account B, impl-5120), 2026-12-02, D358 (a fix from a trusted collaborator is taken at once; the MC
tells the owner after). Branch `task-5120-johnsterid-four-fixes`. Evidence `server/evidence/5120/`. Nothing was sent
upstream (D344): no comment on any pull request. The two Lua pull requests of the same author (#13755, #13756) went
through the installer's VP Lua fixes: [upstream-lua-fixes.md](upstream-lua-fixes.md) section 13.

## 1. Result

- **#13757 (civilizations that cannot have missionaries or inquisitors) is taken** on fork task branches for both pins,
  the author's commit unchanged [C]. The failing case it describes is real on VP64 [L, headless, 2026-12-02]: on a copy
  of the Release-5.5 test database in which every civilization has `Civilization_UnitClassOverrides` (`UNITCLASS_MISSIONARY`,
  `UnitType` NULL), the x64 pin's DLL (`d351d20b3`, release-pgo `989308ca...`, beta 6h1's) and the i0 pin's 32-bit DLL
  (`fa720bb48`, `8ad03b11...`) both stop the game at the first AI turn (turn 0) with a deliberate stop
  (0xC000001D, `PRECONDITION(eUnitNum > -1)` in `CvGlobals::getUnitInfo`, CvGlobals.cpp 4219), called from
  `CvReligionAI::HaveNearbyConversionTarget` <- `CvReligionAI::DoFaithPurchases` <- `CvReligionAI::DoTurn` <-
  `CvPlayer::doTurnPostDiplomacy` (the x64 server's symbolized trace). With the pull request the x64 DLL plays the same game 0 -> 10 (and the release database's control
  plays too); a 20-turn huge late-game smoke on the fixed DLL passes with 0 crashes (section 4).
- **#13754 (the crash handler's stack list follows the EBP chain) is taken for the i0 pin only** (32-bit). It does not
  apply to x64 and the x64 pin is left as it is [C, section 5]: the pull request rewrites the function the x64 port
  already rewrote, reads x86-only register fields, and its frame-pointer walk has no x64 meaning; on the x64 server's
  main thread the DLL's crash handler does not even write the report (the server catches the stop) [L].

## 2. #13757, read line by line [C]

Upstream LoneGazebo/Community-Patch-DLL #13757 (JohnsterID, opened 2026-12-02 02:10 UTC, open when taken). Fetched
read-only (`git fetch <upstream> +refs/pull/13757/head:refs/pr/13757`, 2026-12-02 02:4x EST): head
`0d67060af22b085abc1323ba6bee22fa6bd63952`, one commit (author JohnsterID, 2026-12-01 11:25:40 +1100, "Handle
civilizations that cannot have missionaries or inquisitors") on upstream master `273373027`; two files, +14 -4.

- A `Civilization_UnitClassOverrides` row with `UnitType` NULL takes a unit class away from a civilization;
  `CvPlayer::GetSpecificUnitType` then returns `NO_UNIT` (-1) for it, and `GC.getUnitInfo(NO_UNIT)` fails its
  `PRECONDITION(eUnitNum > -1)`, which ends a release game (it returns NULL only after the check).
- `CvCity::processBuilding` (free units of a building): `if (eFreeUnit == NO_UNIT) continue;` before the
  `SpawnFreeUnit` loop (Borobudur's free missionaries for such a civilization). The free special units above it are not
  touched.
- `CvReligionAI::DoReligionDefenseInCities`: no inquisitor unit -> `return false` before anything else.
- `CvReligionAI::DoFaithPurchases`: the missionary quota is 0 also when `GetSpecificUnitType(missionary class) ==
  NO_UNIT` (as for India's `NoTrain` trait), so the AI does not save faith for missionaries it cannot buy. The
  `UnitClassTypes` overload `GetSpecificUnitType(UnitClassTypes) const` exists at both pins [C].
- `ScoreCityForMissionary`, `ScoreCityForInquisitorDefensive`, `CanHaveInquisitors`: `getUnitInfo` only when the unit
  is not `NO_UNIT`, else NULL, which each function already handles (a strength of 1, or `return false`).
- `HaveNearbyConversionTarget`: no missionary -> `return false` before `GC.getUnitInfo(eMissionary)->GetMoves()`.
  This is the call that stops the game in section 1.
- Behaviour with VP's own data: none (no VP civilization has such a row; the release database has 0 override rows for
  the missionary class) [C, `server/evidence/5120/mkdb.py` on `keep/release-5.5-db`]. Game results with VP's data are
  unchanged by construction [I: every changed branch is taken only for `NO_UNIT`].

## 3. The fork branches [C]

Made in the ticket's own `--shared` clone of the owner's fork clone (`server/evidence/5120/fork_setup.sh`: origin
fetched after D356, the clone's local `master` and `x64` reset to origin there; nothing pushed to either), by
`server/evidence/5120/fork_branch.sh`: cherry-pick without `-x`, the author and author date kept, message verbatim,
committer the fork's public handle (D329); `git range-diff` of each against the pull request's commit is `=`.

| Branch | Base (pin) | Commit | What |
|---|---|---|---|
| `x64-5120-no-missionary-units` | x64 `d351d20b3` (`deps/dll.lock`, 0996's) | `f791d2c7f6ef8ea856eb573c1de5778197eed0bb` | #13757 |
| `i0-5120-no-missionary-units` | i0 `fa720bb48` (`deps/i0.lock`) | `4f14282a5390f8000d59195727e76fe35ce670fb` | #13757 |
| `i0-5120-crash-stack-ebp` | i0 `fa720bb48` | `37f0e25aff91fd189a72e79a47a87341a38eb3cd` | #13754 (32-bit only) |

All three pushed to the fork 2026-12-02 05:11 (`server/evidence/5120/fork_push.sh`; `git ls-remote`: the three at the
commits above, `master` and `x64` unchanged at `3cecd3cd3`). Patches: `server/evidence/5120/fork-x64-f791d2c7f.patch`,
`fork-i0-37f0e25af.patch`.
Lock values if `x64-5120-no-missionary-units` becomes the x64 pin on its own: commit
`f791d2c7f6ef8ea856eb573c1de5778197eed0bb`, describe `Release-5.5-46-gf791d2c7f6`, fingerprint **v1
ae32e9c10fbc43defa974c6b452312a1ffa15fa50b87355d5bdf7ad9e44ec3eb 493 files** (`tools/x64-dll/src_fingerprint.py --git
<clone> --commit f791d2c7f`); i0: `4f14282a5`, `Release-5.5-33-g4f14282a53`. Beta 7's pins (5083) also carry 5119's
#13740, so there the commit is picked on top of the other.
The #13757 commit applies cleanly onto 5119's branch `x64-5119-embarked-sight-refresh` `c42d71f03` too (`git
merge-tree --write-tree` rc 0; #13740 changes only `CvUnit.cpp`) [C]. Trap: `git config core.autocrlf false` set in a clone after its worktrees were checked out marks
every file changed (the build's version string then says "Dirty", as in 5119); `fork_branch.sh` no longer sets it.

## 4. The fixed DLL's runs [L]

Headless on the workstation, one run at a time, MC-B's GO #27131 (2026-12-02); D164 (headless against headless is
like with like); no timing claims (D106: the times below are wall-clock indications only).

- **Database copy** `F:/c5-64bit-work/5120/db-nomiss/Civ5DebugDatabase.db` (`1bc35a52...`), made by
  `server/evidence/5120/mkdb.py` from the Release-5.5 test database `keep/release-5.5-db` (`d27ffe6b...`, unchanged):
  45 rows `(civilization, UNITCLASS_MISSIONARY, NULL)`, one per row of `Civilizations` (the release had 0 override rows
  for the class). Test copy only; nothing of it ships.
- **Game:** `continents-standard-fixed-seed.json` of civ5-headless (Continents, Standard, fixed seeds), new game, turns
  0 -> 10, `server/evidence/5120/run_5120.sh`.

| Run | DLL | Database | Result |
|---|---|---|---|
| x64-pin-nomiss | x64 pin `989308ca...` (`d351d20b3` release-pgo, 0996's layout, server `b8f9e18b...`) | the copy | **stopped at turn 0**, first update: 0xC000001D at `CvPreconditionFailedFormat`, from `getUnitInfo` <- `HaveNearbyConversionTarget` (CvReligionClasses.cpp 12315) <- `DoFaithPurchases` (7455) <- `DoTurn` (6156) <- `doTurnPostDiplomacy`; `CvAssert.log` "Precondition failed in CvGlobals.cpp:4219 Expression: eUnitNum > -1"; run_server exit 2 (02:55) |
| x86-pin-nomiss | i0 pin `8ad03b11...` (`fa720bb48` release, 0996's) in c5h | the copy | **stopped at turn 0**: c5h exit 1 (host 0xC000001D), `crashlogs/crashes.log` "Deliberate stop: a failed ASSERT/PRECONDITION ended the game", DLL `Release-5.5-32-gfa720bb489 Clean` (02:56) |
| x64-fix-nomiss | **#13757 `cfff2ab2...`** (section 3 build) | the copy | **passed, turns 0 -> 10**, 261 updates, Lua errors 0, no `crashlogs/` (04:01) |
| x64-pin-release-db (control) | x64 pin `989308ca...` | the release's (unchanged) | passed, turns 0 -> 10, Lua errors 0 (04:45): the stop comes from the NULL rows |
| smoke-fix | **#13757 `cfff2ab2...`** | the release's (the save's own data) | a copy of `VP55-HUGE_0350-B` (`87fbdfec...`, Huge, turn 350), AI autoplay **350 -> 370 passed**, 590 updates, Lua errors 0, no crash dump; `CvAssert.log` the two diplomacy-response asserts for LEADER_WASHINGTON (CvGame.cpp 6065 / 6159) that 5119's pin and fix arms of the same window also had (04:29-04:33) |

The x64 fix build: `bash server/evidence/5120/build_5120.sh x64` = `tools/x64-dll/build.py --src <worktree at
f791d2c7f> --unlocked --config release-pgo --stubs <copy of 0981's deps-pgo3/stubs> --out F:/c5-64bit-work/5120/dll-pgo
--shorten` through `quietlock.py run` (the pin's locked profile `vp64-126d6de1a` `a74ed8f7...`), 2026-12-02 03:50-03:58:
lld-link rc 0 in 459.5 s (the link place after 255 s behind 5087's relink), 0 undefined symbols, narrowing 799 sites / 0
new, repeatability OK, PGO 15 of 47,436 functions unmatched (0.032 %; the retrain rule asks for a retrain only because
the profile is the pin's, as for 0996 and 5119); DLL `cfff2ab20172a8517923b4bcab3e3cbacabf01cbce8dd023e3709b07614c3182`,
19,175,936 B, version string "0.1b5h3-5-gf791d2c7f6 Clean" (the clone's newest tag is the fork's `0.1b5h3`; the lock's
describe uses `Release-*`). The fix layout is 0996's `layout-pgo/bin` with this DLL and PDB swapped in
(`F:/c5-64bit-work/5120/layouts-sha256.txt`).

## 5. #13754 and x64 [C unless marked]

Upstream #13754 (JohnsterID, head `c09e26dbaa4cb054e294f669452a64c7ddc0e9df`, one commit dated 2026-10-05, on upstream
master `a1a4522ef`), `CvGlobals.cpp` +207 -57: the crash handler's stack list (`AppendStackScan`, called by
`CustomFilter` for `crashes.log`) becomes (a) "caller of invalid eip": `[esp]` first when `eip` is in no module;
(b) the EBP chain, followed while each saved return address is a verified call site; (c) a scan below the first chain
link (at most 8 lines) and past the chain, a value equal to one of the last 8 listed counted, not listed; the call-site
test now needs an E8 target inside the same module and an exact ModRM/SIB length for FF /2; each line says how it was
found and its offset from esp. Still no allocation (address-space exhaustion is the case it is written for). Read line
by line; on 32-bit it is self-contained (static helpers in `CvGlobals.cpp`, no other file).

- **i0 pin:** `CvGlobals.cpp` at `fa720bb48` is byte-identical to the pull request's parent (`a1a4522ef`), so the commit
  applies cleanly (branch `i0-5120-crash-stack-ebp`).
- **x64 pin: not taken, x64 left as it is.**
  1. The x64 pin `d351d20b3` has the x64 port's own `AppendStackScan` (stack slots as `ULONG_PTR`, `pCtx->Rsp` on
     x64, `pCtx->Esp` on x86, RVAs 32-bit; `x64-dll-port.md` 8 "the 8-byte stack scan found real return addresses",
     `upstream-drafts-3505.md`). `git merge-tree` of the pull request's commit onto `d351d20b3` conflicts in that
     function.
  2. Taken as written, it would not compile for x64: it reads `CONTEXT::Esp`, `Ebp` and `Eip` and holds addresses in
     `DWORD`; the x64 `CONTEXT` has `Rsp`, `Rbp` and `Rip` only.
  3. The method itself is 32-bit: x64 code (MSVC and clang-cl) keeps no frame-pointer chain; stack unwinding there
     goes through the image's unwind tables (`.pdata`, `RtlVirtualUnwind`), so an "RBP chain" would stop at once or
     follow stale values [I: the x64 ABI; not measured].
  4. On the x64 server's main path the DLL's `crashes.log` is not written at all [L, 2026-12-02, this ticket's pin run
     `F:/c5-64bit-work/5120/runs/x64-pin-nomiss`]: the stop in `Update` is caught by the server, which writes the
     symbolized trace into `server.log` ("EXCEPTION 0xC000001D in Update (core thread) ... FAILED: exception in
     Update") and ends the run; the run's `crashlogs/` holds only `CvAssert.log` (the failed check's text, see
     `error-report-exe-crash.md` 9.1, which describes the 2026-11-16 state where `CustomFilter` wrote `crashes.log`).
  So the x64 build keeps today's behaviour by not carrying the commit. **For the pins (5083 and later):** a carry that
  merges the i0 branch into an x64 pin must leave `37f0e25af` out (it conflicts in `AppendStackScan` by design); the
  x64 port's version stays. An x64 equivalent (the real unwinder over `.pdata`, still allocation-free) would be its own
  ticket if wanted.
- **The 32-bit forced stop, old list against new:** section 5.1.

### 5.1 One forced stop, the pin's stack list against #13754's [L, 2026-12-02]

The same stop (section 4: the no-missionary database copy, Continents Standard fixed seed, c5h, popups off by the host's
`nopopups.please` marker) on the i0 pin's release DLL `8ad03b11...` and on `i0-5120-crash-stack-ebp`'s release DLL
`e6536b6ba97d572e6258bb8b1a203e6df753cea091855dd8a96f7dd15986091f` (13,479,936 B; `build_5120.sh x86`, inside the link
place, link 351 s, 04:32-04:40). Both `crashes.log` "Deliberate stop", the same crash site (DLL file offset 0x516274).
The DLL lines symbolized offline with each build's PDB (`llvm-symbolizer`, ImageBase 0x10000000;
`server/evidence/5120/crashes-symbolized.txt`; the logs `crashes-x86-*.log`, the host's install path removed):

| Pin `8ad03b11` (24 lines, the old scan) | #13754 `e6536b6b` (12 lines) |
|---|---|
| MSVCP90.dll+0x5e43 | MSVCP90.dll+0x5e43 (scan, esp+0x1c) |
| **HaveNearbyConversionTarget** | **HaveNearbyConversionTarget** (ebp, esp+0x60) |
| **CvReligionAI::DoTurn** | **CvPlayer::doTurnPostDiplomacy** (ebp) |
| CvUnit::UpdateAreaEffect (stale) | **CvPlayer::setTurnActive** (ebp) |
| CvDiplomacyAI::GetSurfaceApproach (stale) | **CvGame::update** (ebp) |
| **CvPlayer::doTurnPostDiplomacy** | **CvDllGame::Update** (ebp) |
| then 18 lines of MSVCR90, the host and ntdll, no `CvGame::update`, no `CvDllGame::Update` | then the host's frames, KERNEL32 and ntdll's thread start (ebp, to esp+0x1220) |

So the new list reaches the outer frames the old one lost at its 24-line limit (`CvGame::update`, `CvDllGame::Update`,
the host's), as the pull request says; it drops the two stale candidates. It also misses `DoFaithPurchases` and
`DoTurn`: those release frames keep no frame pointer, so the chain steps over them, and the scan below the first link
found only the runtime line there (the pull request's own caveat: "it stops where Release code uses EBP as a general
register"). Neither list names `DoFaithPurchases` (inlined or frame-less) [I].

## 6. Not verified

- #13757 on 32-bit with the fix (`i0-5120-no-missionary-units` was not built; the pin's 32-bit stop is shown, the fix
  is the same commit as on x64) and on a game client (headless only, D164); the inquisitor class NULL and Borobudur's
  free missionaries (the other two paths the pull request names) were not provoked: the missionary rows stop the game
  on turn 0 already, and the fixed DLL played 10 turns with them, but no civilization founded a religion or built
  Borobudur in those turns [I].
- `run_d10.py` and the PGO identity sets were not run on the fix (the change can alter game results only where a unit
  class is NULL, which VP's data never has [I, section 2]).
- #13754 on the workstation's real game (only the headless host's crashes.log was compared); its cost (the pull
  request's 0.3-1.3 ms) was not measured (D106).
- The x64 equivalent of #13754 (a `.pdata` unwinder) was not designed or built.

Sources: the pull requests' heads above (read-only refs in `C:/c5-64bit-work/5120/fork`); the pins' sources; the runs
under `F:/c5-64bit-work/5120/runs/` (not committed); `server/evidence/5120/`.

## 7. Eight DLL fixes by JohnsterID, 2026-12-02: merged #13719, #13722, #13725, #13731, #13732, #13733; PR heads #13746, #13747 (ticket 5124)

Ticket 5124 (p7, account B, impl-5124), 2026-12-02, D358. Branch `task-5124-upstream-johnsterid-merged`, evidence
`server/evidence/5124/`. Upstream merged these on 2026-12-02 03:22-03:47 EST as squash commits on master (no pull
request heads needed). The same batch's two Lua fixes (#13723, #13706) went through the installer:
[upstream-lua-fixes.md](upstream-lua-fixes.md) section 14. Left out: **#13705** (AI-only majors' espionage instances,
`81d794cb0`) because upstream reverted it 25 minutes later (#13758, `efee820d3`, azum4roll); **#13726** (`721ec3fba`)
because it only moves notification texts between the Community Patch and Vox Populi databases, with no behaviour
change for a VP player, and it is mod data that reaches players with VP's release, not DLL code. #13750 is already in
VP64 (5113). Nothing was sent upstream.

Added the same day (MC #27398, acceptance 5; impl-5124b 12:4x): **#13746** and **#13747**, two pull requests of the
same author not yet merged upstream, taken as their pull request heads have them (one commit each; fetched read only as
`refs/pull/1374x/head`). The row text in 7.1 and the heads in 7.2 and 7.5 are current; the first six-commit heads
(`fb4440eb6` / `8c008acd0`) are kept as one-line traces.

### 7.1 The six, read line by line [C: `git show` in `C:/c5-64bit-work/5124/fork`, upstream master `8cbddf877`]

| PR | Upstream commit | File(s) | What changes | Behaviour for a VP player |
|---|---|---|---|---|
| #13731 | `c1dcb6ba7` | `Lua/CvLuaPlot.cpp` +2 -2 | `Plot:CalculateNatureYield(eYield, ePlayer)` read the player from argument 2 (the yield), now from 3 | none in shipped Lua (no caller); a mod's call gets the player it passes. Shown in 7.3 |
| #13725 | `5475edfaf` | `CvPreGame.cpp` +3 -1 | `setNumMinorCivs` keeps `min(n, MAX_MINOR_CIVS)` | a setup that asks for more city-states than slots (41 standard, 20 in 43-civ) shows and keeps the slot count; the game placed that many already |
| #13732 | `883644a4e` | `Lua/CvLuaCity.cpp` +2 -1 | `City:CanBuyPlot` returns false when `GetNextBuyablePlot` gives no plot, instead of `pPlot->getX()` through NULL | none in shipped Lua (no caller); a crash of a mod's call removed. Shown in 7.3 |
| #13733 | `a9343f76b` | `CvAdvisorCounsel.cpp` +3 -3 | the three city-state dispute levels pass `eStatement = NO_DIPLO_STATEMENT_TYPE` to `DoMinorCivCompetitionStatement` (was uninitialised; the function returns at once unless it is NO_DIPLO_STATEMENT_TYPE) | the foreign advisor's "competing with us for the alliance of" counsel shows in every build, not by stack luck |
| #13722 | `b765f9d20` | `CvAdvisorCounsel.cpp/.h` +35 -166 | the counsel list (50 fixed slots, entries past 50 dropped with an assert each) becomes a growing vector: `AddCounselEntry` (push_back) replaces `SetCounselEntry(index, ...)`, `Reset` clears, sorts over begin/end | all counsel shown late in big games; UI only, built for the active player on request, not saved |
| #13719 | `00833805b` | `CvBuildingClasses.cpp` +1 | `PRECONDITION(m_iBuildingClassType != NO_BUILDINGCLASS, "Mod error: Building %s has BuildingClass %s, ...")` where the building row is read | the same stop for a broken mod's building, now naming building and class; nothing for VP's own data |
| #13746 | PR head `4120e9fff` (author date 2026-11-30) | `Lua/CvLuaGame.cpp` +1 -1 | `Game.IsWorldWonderClass(eClass)` reads the class from Lua index 1 again (index 2 since upstream #10100; a dot call has nothing there, so every call answered for class 0) | world wonder tooltips list the yields other buildings add to world wonders (`InfoTooltipInclude.lua` 1552, the only shipped caller, a dot call); a colon call now reads the Game table and answers false. Shown in 7.3a |
| #13747 | PR head `c5997bc52` (author date 2026-12-01) | `CvPlayer.cpp/.h` +28 -53 | new `CvPlayer::IsGoodyTechAllowed(eTech)` (the `GoodyHutCanResearch` event, `MOD_EVENTS_GOODY_TECH` path or the script-system TestAll); `canReceiveGoody` accepts the tech goody when any candidate tech is allowed (it called the event for the first candidate only and then used the database result, not the event's answer), `receiveGoody` uses the same function | none for VP (its goody huts have no tech reward [C: `(2) Vox Populi/.../PreDifficultyChanges.sql` deletes `HandicapInfo_Goodies`, `DifficultyChanges.sql` adds no `GOODY_TECH`; Community Patch alone does give it]) and none without `GoodyHutCanResearch` listeners (VP registers none; `EVENTS_GOODY_TECH` 0, only a commented example in `NewCustomModOptions.xml`); with a mod whose listener refuses every tech, another goody instead of the precondition stop in `receiveGoody` [C, not run] |

Checks against our own code [C]:
- `Game.GetAdvisorCounsel` (`CvLuaGame::lGetAdvisorCounsel`, fix branch line 2219) iterates `m_aCounsel.size()` and
  stops at the first `NO_ADVISOR_TYPE`: it works with the vector (no empty slots left to stop at).
- `setNumMinorCivs` is called by the EXE through `ICvPreGame1` (the PreGame Lua table is the EXE's,
  [player-limits.md](player-limits.md)); on the product route `numMinorCivs` is a `mirror:pregame` getter in
  `proxy/model/policy-table.tsv` but has no local hook (`proxy/src/proxy_hooks_local.cpp` mirrors slotStatus,
  civilization, playerColor and isNetworkMultiplayerGame only), so the EXE reads the server's clamped value. The EXE's
  launch fill fills minor slots from 22 for `numMinorCivs` slots ([player-limits.md](player-limits.md), 0x50B090): with
  the clamp it fills no more slots than the DLL can place [I].
- The headless server's Lua has no `PreGame.SetNumMinorCivs` (the binding is the EXE's): #13725 is checked live only.
- No x64 port change touches these eight functions; each commit applies to both pins unchanged (7.2).
- #13746 and the proxy [C, 2026-12-02]: `proxy/model/lua.json` records `Game.IsWorldWonderClass` with its argument at
  `pos` 2 (extracted from the pin's source), but no runtime code reads the model's argument positions (only
  `proxy/gen/classify.py` and `extract_lua.py` use the file) and the function is not in the proxy's pure-binding
  lists, so the product route forwards the call as the DLL answers it. The model regenerates to `pos` 1 when a
  build's pin carries #13746 (`proxy/build_proxy.py` step 1, model files committed with that pin change).

### 7.2 The fork branches [C]

In the ticket's own `--shared` clone (`server/evidence/5124/fork_setup.sh`: origin fetched, local `master` and `x64`
reset to origin there = `3cecd3cd3`, upstream master fetched read only), `server/evidence/5124/fork_branch.sh`: the six
picked without `-x` in upstream's order, author and author date kept, message verbatim, committer the fork's public
handle (D329); `git range-diff` against upstream's commits `=` for all six on both branches.

| Branch | Base (pin) | Head | Describe |
|---|---|---|---|
| `x64-5124-johnsterid-merged` | x64 `d351d20b3` (`deps/dll.lock`) | `79d1593d75e59fc4c0d9a0608db004db2bf8a4eb` | `0.1b5h3-12-g79d1593d75` |
| `i0-5124-johnsterid-merged` | i0 `fa720bb48` (`deps/i0.lock`) | `b60a44aa0742b6216ad3abfe5eee1c784f6468dd` | `Release-5.5-40-gb60a44aa07` |

(Corrected 2026-12-02 12:4x by impl-5124b; was: the six-commit heads `fb4440eb6` `0.1b5h3-10-gfb4440eb63` and
`8c008acd0` `Release-5.5-38-g8c008acd02`, before #13746 and #13747.)

Commits on x64: `46182facc` #13731, `5b350abd5` #13725, `d4ab95489` #13732, `31c594f13` #13733, `17ec4f116` #13722,
`fb4440eb6` #13719, `27706f289` #13746, `79d1593d7` #13747; on i0: `c1ae0ec18`, `bcaee5313`, `cea5eebbd`, `dfad2a1fd`,
`6b454a08a`, `8c008acd0`, `52187d303`, `b60a44aa0`. #13746 and #13747 were picked the same way (in that order, onto the
existing worktrees, committer set with `git -c user.name/user.email`), `range-diff` against `refs/pull/13746/head` and
`refs/pull/13747/head` `=` on both branches. For beta 7's
pins (5083): `git merge-tree --write-tree` of the x64 branch with `x64-5119-embarked-sight-refresh` and with
`x64-5120-no-missionary-units`, and of the i0 branch with `i0-5120-no-missionary-units` and `i0-5120-crash-stack-ebp`:
all clean (no shared file; checked again with the eight). PUSH: 7.5.

### 7.3 The x64 fix DLL and its headless runs [L, 2026-12-02, workstation]

Build (`bash server/evidence/5124/build_5124.sh x64`, 05:27-05:38; started before MC-B's GO, which every link needs:
D121, MC-B #27328): `tools/x64-dll/build.py --src <x64-wt at fb4440eb6> --unlocked --config release-pgo --stubs <copy of
0981's deps-pgo3/stubs> --out F:/c5-64bit-work/5124/dll-pgo --shorten` through `quietlock.py run`, the pin's profile
`vp64-126d6de1a`: lld-link rc 0 in 403.6 s, 0 undefined symbols, narrowing 799 / 0 new, repeatability OK, PGO 17 of
47,436 functions unmatched (0.036 %; the retrain warning only because the profile is the pin's, as for 5119 and 5120);
DLL **`b0c03d612803ecb5afe188f899bde85fb45030b9ca6414227253c0dc3850a738`**. The format-string `PRECONDITION` of
#13719 compiles on x64 as it is. Arms: `F:/c5-64bit-work/5124/layout-pin/bin` (0996's `layout-pgo/bin`, DLL
`989308ca...` = `d351d20b3`, server `b8f9e18b...`) and `layout-fix/bin` (the same with this DLL and PDB).

Probe runs on MC-B's GO #27328, one at a time, headless (D164: like with like), on a copy of `VP55-HUGE_0350-B`
(`F:/c5-64bit-work/5124/saves/5124-HUGE_0350-B.Civ5Save`, `87fbdfec...`, Huge, turn 350, active player 0):
`sh server/evidence/5124/run_5124.sh probe <layout bin> <run dir> <save>` (`run_server.py --load ... --lua-probe
server/evidence/5124/probe_5124.lua`, one turn). Results (lines `P5124|` of each run's `Logs/Lua.log`):

| Read | Pin `989308ca` | Fix `b0c03d61` |
|---|---|---|
| Advisor counsel, five reads (#13722, #13733) | 25 entries (economic 10, military 10, foreign 4, science 1), city-state rival 0, each read | the same: 25, 10/10/4/1, rival 0 |
| `CalculateNatureYield` summed over the map, (player, yield) (0,food) / (0,prod) / (1,food) / (1,prod) (#13731) | 13,026 / 2,343 / 13,026 / 2,343: the player is the yield's number | 13,026 / **2,455** / **11,414** / 2,343: each player's own resource visibility |
| `City:CanBuyPlot(false/true)` over the majors' cities (#13732) | **stopped** at the first city with no plot left (Thebes, player 0): `EXCEPTION 0xC0000005 ... read of 0x2` in `CvLuaCity::lCanBuyPlot` -> `CvPlot::getY` (symbolized with the pin's PDB, `llvm-symbolizer --relative-address`), run_server exit 2 | 93 cities, **23 with no plot left, each returned** (false), 68 true answers |

So #13731 and #13732 change what their bindings give, as the pull requests say, and the pin's #13732 crash is real on
VP64's x64 DLL. The counsel list of this save has 25 entries (under the old 50), and no rival of player 0 has a
city-state dispute with it here, so #13722 and #13733 show no difference on this save (looked at live: 7.4).

Found on the way (not one of the six) [L]: on the fix, `City:CanBuyPlot` for a **city-state's** city (the probe's second
pass; Trowulan, player 22, next plot unowned) stops the game with a failed `PRECONDITION(ePlayer >= 0 && ePlayer <
MAX_MAJOR_CIVS)` in `CvDiplomacyAI::GetBorderPromiseState` (CvDiplomacyAI.cpp 6305, `CvAssert.log`; exception
0xC000001D at `CvPreconditionFailedFormat`). #13732 does not touch that path and the shipped Lua calls `CanBuyPlot` only
for the active player's city, so it is a mod-only stop; the pin has the same code [C: none of the six touches
`CvCity.cpp` or `CvDiplomacyAI.cpp`], not run there because the pin stops earlier. Not followed up (an upstream report
would be the owner's call, D344).

20-turn smoke: 7.4.

### 7.3a The eight-commit DLL and its headless runs [L, 2026-12-02 12:42-13:0x, workstation, impl-5124b]

The DLL above (`b0c03d61`, six commits) is superseded by this one for every later run. Build on MC-B's GO #27467
(D121): `bash server/evidence/5124/build_5124.sh x64` of `x64-5124-johnsterid-merged` at `79d1593d7`, same profile
and stubs: compile 178/178 in 54.7 s, lld-link rc 0 in **329.0 s** (peak private 10.9 GB), 0 undefined symbols,
repeatability OK, narrowing 799 / 0 new (9 gone), PGO 20 of 47,436 functions unmatched (0.042 %; retrain warning as
before); DLL **`a9eb1a9647ae961c9a35e1b0c528f9715fb9405731d6588364e043c9501fbe28`** (19,207,680 B), copied into
`F:/c5-64bit-work/5124/layout-fix/bin` (server `b8f9e18b...` in both arms, pin DLL `989308ca...` unchanged).

Probe again on the same GO, same save copy (`87fbdfec...`), the probe with its new WONDER part
(`server/evidence/5124/probe-fix-b.txt`, `probe-pin-b.txt`):

| Read | Pin `989308ca` | Fix `a9eb1a96` |
|---|---|---|
| Counsel, five reads | 25 (10/10/4/1), rival 0 | the same |
| `CalculateNatureYield` (0,food)/(0,prod)/(1,food)/(1,prod) | 13,026 / 2,343 / 13,026 / 2,343 | 13,026 / 2,455 / 11,414 / 2,343 (as 7.3) |
| `Game.IsWorldWonderClass(row.ID)` over the 226 building classes, against the data (`MaxGlobalInstances ~= -1`: 76 classes) (#13746) | **0 true**; agrees with the data for 150 (every non-wonder class only) | **76 true, agrees for all 226** |
| `Game:IsWorldWonderClass(1)` (colon form) | false | false (reads the Game table, as the PR says) |
| `City:CanBuyPlot` over the majors' cities | stopped in `lCanBuyPlot` (the same 0xC0000005, read of 0x2) | 93 cities, 23 with no plot left, all returned, 68 true |

The fix arm again stops afterwards at the probe's city-state pass (Trowulan, the `GetBorderPromiseState`
PRECONDITION of 7.3: mod-only, not one of the eight), so both arms end `run_server` exit 2 by the probe's design; the
lines above come before it. #13747 is not probed: VP's goody huts have no tech reward and nothing in VP registers
`GoodyHutCanResearch`, so no headless run of a VP save can reach the changed branch without a test mod [C: 7.1].

### 7.4 The 20-turn smoke and the live look

- **Smoke [L, 2026-12-02 05:46-05:51]:** `sh server/evidence/5124/run_5124.sh smoke F:/c5-64bit-work/5124/layout-fix/bin
  <run> <the save copy> 370`: **passed, 350 -> 370**, 0 crashes, `run_server` exit 0, 284.9 s of autoplay (a wall-clock
  indication only, D106); `CvAssert.log` the two diplomacy-response asserts for LEADER_WASHINGTON (CvGame.cpp 6065 /
  6159) that 5119's and 5120's arms of the same window also had. The run's one Lua error is the server's own final
  summary write (`=summary:19`, `io.open` of the run folder's summary file returned nil; the turn-0 summary was
  written), not game Lua [L: `server.log` 289.364]; 5120's smoke had none (it ran without `--dll-logs`). Cause found by
  ticket 5126 (2026-12-02): `--dll-logs` filled the C runtime's 512 streams, fixed in the server
  ([server-host.md](server-host.md) section 20; replaces "cause not followed").
- **Smoke of the eight-commit DLL `a9eb1a96` [L, 2026-12-02 12:50-12:53, GO #27467]:** the same command, run
  `F:/c5-64bit-work/5124/runs/smoke-fix-b`: **passed, 350 -> 370**, 0 crashes, `run_server` exit 0, autoplay 136.4 s
  (a wall-clock indication only, D106: the 05:46 run shared the machine with other work), peak working set 245 MB; the
  same two LEADER_WASHINGTON asserts and the same final-summary Lua error, nothing else
  (`server/evidence/5124/smoke-fix-b.txt`). This is the smoke of record; the 05:46 run is of the six-commit DLL.
- **Live look** (advisor counsel screen, the setup's city-state count): section 7.6.

### 7.5 Push and lock values [C]

Both branches pushed to the fork again 2026-12-02 12:39 with #13746 and #13747 (a fast-forward of the 05:52 push;
`git ls-remote`: `x64-5124-johnsterid-merged` `79d1593d7...`, `i0-5124-johnsterid-merged` `b60a44aa0...`, `master`
and `x64` unchanged at `3cecd3cd3`). Patch of the eight x64 commits: `server/evidence/5124/fork-x64-79d1593d7.patch`
(`fork_push.sh` writes it). Lock values if `x64-5124-johnsterid-merged` became the x64 pin on its own: commit
`79d1593d75e59fc4c0d9a0608db004db2bf8a4eb`, fingerprint **v1
b78a9bb133168dfe646e06cbf1760fb69e814b9102bde5c356b76474bcee6ca3 493 files**
(`tools/x64-dll/src_fingerprint.py --git <clone> --commit 79d1593d7`); i0 `b60a44aa0`, `Release-5.5-40-gb60a44aa07`.
(Corrected 2026-12-02 by impl-5124b; was: `fb4440eb6`, fingerprint `v1 7febceb7...`, i0 `8c008acd0`, the six only.)
Beta 7's pins (5083) carry 5119's and 5120's branches too: the eight merge with both cleanly (7.2). Credits for the
notices: each pull request and its author (JohnsterID), D346; #13746 and #13747 were open pull requests when taken,
so the notices name them as such until upstream merges them.

### 7.6 The live look [L, 2026-12-02 14:03-14:44, c5h-55-c (VP 5.5 mods form, EXE build 26577625), impl-5124b, GO #27494/#27587]

Setup: `server/evidence/5124/drv_5124.sh c5h-55-c` `snap` (ModdedSaves and Saves single/auto with prev, 38 files),
`install` (the TEST installer `e116ad5c...` of 14.2: 0.1b6h1's std take + this branch's Lua rows, exit 0), `dllswap`
(the installed `VP64/CvGameCore_Expansion2_x64.dll` `250d5509...` -> the eight-commit fix `a9eb1a96...`, `manifest.json`'s
`x64_dll.sha256` set to it), then one new Tiny game (Continents, quick, Prince), hidden, one D155 watcher per launch.

- **First start with `cp,vp` (L1): the WorkerPlanner box.** The EXE raised `Texture Load Error` / `Unable to load texture
  [DC45_WorkerPlanner.dds]` at the load (14:14:14), the known box of an EUI instance started without the (3a) mod
  ([terrain-bake-slow-first-use.md](../05-graphics-composition/terrain-bake-slow-first-use.md) 7.8; runbook trap; ticket
  5109). OK pressed under MC-B's coordinator override (#27616), the game stopped at turn 0 by the launcher's stop. So
  **`drv_5124.sh new` takes `cp,vp,eui` on a mods55 instance**; a no-EUI look (needed for #13723's production list)
  needs an instance without `UI_bc1` or the box pressed under an override at each start.
- **Second start with `cp,vp,eui` (L2), turn 0, `look L2`** (`look.lua` in InGame, `diplo.lua` in DiploCorner, through
  `tools/harness/lua.py`): capital Paris founded; `Game.GetAdvisorCounsel()` 5 entries (one each for economic,
  military, foreign, two science), rival 0 (turn 0: no city-state dispute yet, so #13733's text cannot show here);
  `PreGame.SetNumMinorCivs(60)` **read back 41 = `MAX_MINOR_CIVS`** (#13725's clamp, through the EXE's PreGame binding
  into the server's DLL), the old value 8 back; `Game.IsWorldWonderClass` **76 of 76 world wonder classes true, agrees
  with the data for all 226 classes** (#13746 live through the proxy's forwarded Game table); `Lua.log` 0 error lines.
- DiploCorner's state: `Exe.CanScheduleResync()` answered `false, not_ui_thread` and the Force Resync button is hidden
  (single player). The harness's Lua channel does not run on the EXE's UI thread, so this read cannot show the UI-thread
  answer of 14.3 (`not_implemented`); the button's state is as 14.3 says [L for hidden; I for the reason on the UI
  thread].
- The Advisor Counsel picture (`counsel L2`, DIAGNOSTIC, Visual Checks `vc-20261202-142933-workstation-6785`, kept in
  the work folder, outside git) shows the map at turn 0 with **no interface drawn at all**: the screen did not show in
  the capture. Not followed (the counsel list is read above); the picture is no evidence about #13722's screen.
- End: both games stopped by the launcher's stop at turn 0; `dllback` (DLL `250d5509` and manifest `0f248a4d` back by
  hash); `remove` (remover exit 0; the differences against the before-list only logs, caches and VP64 run outputs);
  `saves-back --remove-new` (38 files equal by hash, no new file); `provision.py verify c5h-55-c --quick` ok; released
  14:44 (#27653). A stale `cache/stats.db-journal` of 2026-12-01 05:36 on the copy (the remover's warning) is older
  than this run and was left as it was.

## 8. Ticket 5132: net messages the DLL trusts, guarded on both pins

Ticket 5132 (p7, account B, impl-5132), 2026-12-02, MC-B GO #27697 / #27740, scope widened by the MC (#27721, acceptance
item 8). Branch `task-5132-net-message-guards`; evidence `server/evidence/5132/`. Not an upstream pull request and not a
patch fault: found by epic 5300's live run (5303's `net_orders.lua` sent every `Network.Send*` with test arguments on
c5h-55-c; lead-5300 #27509, #27521, #27584). Nothing was sent upstream (D344).

### 8.1 The class [C, source of both pins and of upstream master]

A net message reaches `CvDllNetMessageHandler::Response*` on every machine of the game; the handlers check only that
the player index is in range and the game is initialized, then trust the rest. The stock UI never sends these without
their state, but a multiplayer peer that is out of step (a desync) or a modded UI can, and each one then stops the
receiver's game:

| Message (`Network.Send*`) | Missing state | Where it stops (x64 pin `d351d20b3`) |
|---|---|---|
| `ArchaeologyChoice(player, choice)`, any choice | no finished dig | `CvPlayerCulture::DoArchaeologyChoice` calls `CultureHelpers::GetArtifact(pPlot)` with the NULL plot of `GetNextDigCompleteArchaeologist` BEFORE its switch; `GetArtifact` reads `pPlot->GetArchaeologicalRecord()` (CvCultureClasses.cpp 2853, 6201): access violation (5303 saw a read at 0x1bc, with choice 1 at 12:49 and 0 at 13:02) |
| `StageCoup(player, spy)` | no spy with that index | `CvPlayerEspionage::CanStageCoup`'s `PRECONDITION(uiSpyIndex < m_aSpyList.size())` (CvEspionageClasses.cpp 3604): a deliberate trap (`BUILTIN_TRAP` in `CvPreconditionFailedFormat`), checked before VP's `MOD_BALANCE_NO_COUPS` |
| `MoveSpy(player, spy, ...)` | no spy with that index | the same precondition in `ExtractSpyFromCity` (target city -1; 2873) or `MoveSpyTo` (2788) |
| `ChangeIdeology()` | no ideology, no preferred ideology, or the preferred one already adopted | `CvPlayerPolicies::DoSwitchIdeologies`' `PRECONDITION(eOld != eNew && eNew != NO && eOld != NO)` (CvPolicyClasses.cpp 5630; i0 5627), reached after the handler already set the anarchy turns |
| `LeagueVoteEnact`, `LeagueVoteRepeal`, `LeagueVoteAbstain`, `LeagueProposeEnact`, `LeagueProposeRepeal`, `LeagueEditName` | no league with that id (e.g. league 0 before the World Congress) | `CvGameLeagues::GetLeague(eLeague)` returns NULL and the handler dereferences it (the first five check only `eLeague != NO_LEAGUE`; `EditName` checks nothing) |

`ASSERT` is not fatal (a dialog or log line under `CVASSERT_ENABLE`), `PRECONDITION` is (CvGameCoreDLLPCH.h 83,
CvGameCoreUtils.cpp 467-484). The i0 pin `fa720bb48` has the same two handler and culture files byte for byte and the
same espionage and policy code (the files differ only in x64 save casts and a `VP64_SPEED_DANGER` scope) [C].
Upstream master `8cbddf877` (2026-12-02 16:56 +0800, fetched read-only) has all of it unguarded [C]; an upstream note
is the owner's call (D344).

### 8.2 The guards [C]

One commit on each fork task branch (local until the READY push): `x64-5132-net-message-guards` `83a7804be` on the x64
pin, `i0-5132-net-message-guards` `c59d7c541` on the i0 pin; the same diff (+76 -8 in `CvDllNetMessageHandler.cpp` and
`CvCultureClasses.cpp`; the handler file was copied, as the pins' copies are identical). Each guard returns without
effect and writes one `CustomMods.log` line (the first 20 refusals of the handlers together, and separately the first
20 of the archaeology choice, per process; the line names the message, the player and the index or league):

- `DoArchaeologyChoice` returns when `GetNextDigCompleteArchaeologist` gives no plot (inside the function, so the AI's
  call from `CvPlot` after a dig is covered too; that call always has its plot).
- `ResponseStageCoup` and `ResponseMoveSpy` refuse an index outside `0 .. GetNumSpies() - 1`.
- `ResponseChangeIdeology` refuses before the anarchy turns when the current ideology (`GetLateGamePolicyTree`) or the
  preferred one is `NO_POLICY_BRANCH_TYPE` or they are equal (exactly the precondition's terms).
- The six league handlers take the league through `GetNetMessageLeague` and return on NULL.

A message with its state takes the same path as before. No options key (D255: a robustness fix).

### 8.3 No offline failing-first case exists [C]

Neither headless host has a Lua `Network` table (server.exe's `srv_lua.cpp` and civ5-headless's host Lua register no
such table), their net loopbacks (`server/src/srv_ifaces.cpp` `NetQueue`, civ5-headless `HHEngineUtility::DeliverNetMessages`)
carry only the messages the DLL itself sends, and the DLL never sends any of these (no `gDLL->Send*` call for them in the
source). Only the EXE's `Network.Send*` reaches the handlers, so the failing-first cases ran live (MC-B's GO #27697,
#27864), and the headless part is an identity smoke of the AI paths.

### 8.4 Results

Headless identity smoke [L, 2026-12-02 16:07-16:19, workstation]: a copy of `VP55-HUGE_0350-B` (5120's copy, SHA-256
`87fbdfec...`) played 350 -> 370 by `run_server.py --load` in one layout (0996's `layout-pgo/bin`, server.exe `b8f9e18b...`)
with the pin's release-pgo DLL `989308ca...` and with the fix's `7691b870...` (release-pgo of `83a7804be` with the pin's
locked profile): both exit 0, 590 updates, `final-summary.txt` byte-identical (`b78005e8...`), no `CustomMods.log` in
either run (no refusal: the AI's own archaeology, espionage, league and ideology paths are untouched).
`server/evidence/5132/smoke_5132.sh`, outputs `smoke-pin.txt`, `smoke-fix.txt`, `smoke-final-summary-T370.txt`.

Live, pin [L, 2026-12-02, c5h-55-c (VP 5.5 mods form, EXE 26577625), the 0.1b6h1 installer laid, its x64 DLL `250d5509...`
(fork `d351d20b3`), a new Tiny Continents game, 1 AI, no city states, turn 0; the state read first through the Lua channel:
0 archaeologists, 0 spies, 0 leagues, ideology -1; one message per launch through `lua.py` in the InGame state;
`server/evidence/5132/drv_5132.sh`, `arm_5132.sh`]:

| Message sent | Result on the pin |
|---|---|
| `Network.SendArchaeologyChoice(0, 0)` (do nothing) | stopped at once: `crashes.log` "Access violation: read of 0x00000000000001bc (NULL or near-NULL object)" in the x64 DLL, the D119 report written (17:13) |
| `Network.SendStageCoup(0, 99)` | stopped at once: deliberate stop, `dll-fatal.txt` check `uiSpyIndex < m_aSpyList.size() (CvEspionageClasses.cpp:3604)` (17:23) |
| `Network.SendChangeIdeology()` | stopped at once: `dll-fatal` check `eOldBranchType != eNewBranchType && eNewBranchType != NO_POLICY_BRANCH_TYPE && eOldBranchType != NO_POLICY_BRANCH_TYPE at CvPolicyClasses.cpp:5630`, the patch's popup shown (17:34) |
| `Network.SendMoveSpy(0, 99, -1, -1, false)` (extract) | stopped at once: `dll-fatal` check `uiSpyIndex < m_aSpyList.size() at CvEspionageClasses.cpp:2873` (`ExtractSpyFromCity`), popup (17:48) |
| `Network.SendLeagueVoteEnact(0, 0, 0, 1, 0)` (league 0, none founded) | stopped at once: `crashes.log` "Access violation: read of 0x0000000000000088" in the x64 DLL (the NULL league), the server's death reported as `PeerDied`, popup (18:00) |

The other five league messages were not sent on the pin (each stop costs a launch, 7-10 min on the loaded workstation);
their stop is the same NULL `GetLeague` dereference by the source [C]. In the first two stops `vp64helper.exe` could not
be started (`CreateProcessW error 1114` in `server.log`; lead-5300 saw the same on the cloaked harness launch), so no
popup there; the report folder was written each time.

Live, fix [L, 2026-12-02 18:05-18:24, the same instance and game set-up]: the fix's DLL `7691b870...` put in place of the
installed one and the manifest's `x64_dll.sha256` set to it (both kept by SHA-256 and put back by hash after; the proxy
accepted the swapped DLL). At turn 0 (same state as above) all eleven messages in one chunk, in this order:
ArchaeologyChoice 0 and 1, StageCoup 99, MoveSpy 99, ChangeIdeology, LeagueVoteEnact, LeagueVoteRepeal,
LeagueVoteAbstain, LeagueProposeEnact, LeagueProposeRepeal, LeagueEditName (league 0). The proxy's call counts show all
eleven `Response*` calls delivered to the server's DLL; the game went on (a 60 s watch), turn 0 ended and turn 1 came
back (`turns.py end` / `wait`, rc 0), then an in-game exit. The server's `Logs/custommods.log` (lower case in the run
folder) holds exactly eleven refusal lines, one per message (`server/evidence/5132/live-fix-custommods-refusals.txt`);
the pin runs hold none. Both archaeology lines name choice 0, although the second chunk call passed 1 [L]: the binding
takes (player, unit index, choice), so the 1 was a unit index and the choice was absent (section 26.8, 2026-12-12; was:
"unexplained (the EXE's binding or the proxy's marshalling of the enum) [I]"). The arms' own log: `live-arms-c5h-55-c.txt`.

A first try on c5h-55-mpk2 (VP 5.5 modpack form on F:) failed for a reason outside the ticket: two launches stalled
before any window or log at 25 s of CPU right after the NVIDIA D3D start (`no main window after 120 s`), with F:
saturated (the installer took 11 min there, 2 min on C:) [L]; the same launch on c5h-55-c (C:) took 19-23 s.

Builds [L, 2026-12-02]: x64 release-pgo of `83a7804be` with the pin's locked profile `vp64-126d6de1a` (one LTO link,
774 s, `7691b870...`; the build warns that the profile was trained on `126d6de1a`, as every pin build does); 32-bit release
of `c59d7c541` (`563628ae...`; the i0 pin's own build is `8ad03b11...`). `server/evidence/5132/build_5132.sh`. A first
x64 link of the three-message commit `c9d8daf27` (`d2430348...`) was superseded by the widened scope and left unused on F:.

### 8.5 For the known-crash list and the pins

- Player path: multiplayer only (a peer out of step, or a modded UI); single player sends none of these without its
  state. Stock 32-bit VP has the same code, so the 64-bit patch neither adds nor removes the fault [C].
- Into beta 7's pins via 5083: the two fork branches above, one commit each, no game-result change (the smoke above).
- Upstream (D344, the owner's call): upstream master `8cbddf877` has the same unguarded handlers [C]; nothing was sent.

### 8.6 Not verified

- The 32-bit DLL with the guards was built but not run: no headless host can send these messages and the live arms
  used the x64 server; the i0 branch carries the same diff on byte-identical files [C].
- Five league messages (VoteRepeal, VoteAbstain, ProposeEnact, ProposeRepeal, EditName) stopped on the pin by source
  reading only; all eleven were refused live on the fix.
- A message WITH its state (a finished dig, a spy, a league, an ideology switch) after the guards: the guards' conditions
  are exactly the callees' checks [C], and the 20-turn AI smoke is identical, but no human path with state was played.
- ~~Why the second archaeology refusal logs choice 0 (section 8.4).~~ Explained by the binding's argument order (26.8,
  2026-12-12).
- `run_d10.py` and the PGO identity sets were not run on the fix.

Sources: the pins' and upstream master's sources (read-only in `C:/c5-64bit-work/5132/fork`); the run folders under
`C:/c5-64bit-work/5132/runs/` (headless) and `C:/c5-64bit-work/5132/run/inst-c5h-55-c/` (live; not committed: they hold
user paths); `server/evidence/5132/`.

## 9. #13761: the tactical AI keeps better plans when every score is negative (ticket 5145)

Ticket 5145 (p6, account B, impl-5145), 2026-12-02, D358 (trusted author). Branch `task-5145-tactical-negative-floor`;
evidence `server/evidence/5145/`. Upstream pull request #13761 (CIVITAS-John), OPEN when taken, fetched read only into the
ticket's own `--shared` clone as `refs/pr/13761` (`server/evidence/5145/fork_setup.sh`, 2026-12-02 19:0x EST): head
`bc7817fc7120b58bddd19225b0b1b6dd8439a497`, one commit ("Keep better tactical plans when scores are negative", author date
2026-12-02 17:41:39 -0600) on upstream master `8cbddf877`, one file, +1 -1. Nothing was sent upstream (D344).

### 9.1 The line, read [C: `git show refs/pr/13761`; both pins' `CvTacticalAI.cpp`]

`TacticalAIHelpers::FindBestUnitAssignments` (line 12590 on both pins) searches tactical positions. The i0 pin
`fa720bb48`'s `CvTacticalAI.cpp` is the pull request's pre-image blob `c5f8f5b23` exactly; the x64 pin `d351d20b3`'s
differs from it in one line only, an x64 port line in `makeNextAssignments` (9460, `max<size_t>`), so the pick applies
to both unchanged. A completed position whose finish moves are acceptable but which neither kills nor
improves the arrangement (`isKillOrImprovedPosition` false) is rejected for lack of progress, and
`CvTacticalPosition::addFinishMovesIfAcceptable` raises `iBestNoProgressScore` (start `INT_MIN`) to its `getScoreTotal()`
(an `int`). The best completed position is then used only if it reaches a floor set by that rejected score; else the
search returns no assignments and its units stay free for other tasks. The floor came in with upstream #13578 (the same
author, squash `70057b94e`, 2026-11-21, "Stop rewarding the tactical AI for ending a unit's turn in place"), which both
pins carry.

| | Condition for using the best plan |
|---|---|
| Pins | `iBestNoProgressScore == INT_MIN \|\| score >= 0.8 * iBestNoProgressScore` |
| #13761 | `iBestNoProgressScore == INT_MIN \|\| score >= (iBestNoProgressScore < 0 ? iBestNoProgressScore : 0.8 * iBestNoProgressScore)` |

For a positive rejected score N the floor stays 0.8 N; for N = 0 both are 0. For a negative N, 0.8 N lies above N
(N = -100: floor -80), so the pins threw away a plan scoring between N and 0.8 N, one at least as good as the plan
rejected for no progress, and the units got no tactical orders from that search. With #13761 the floor is N itself: such
a plan is used. Only AI tactical choices change; nothing in the save format, the interface or the EXE's calls. The
conditional's type is `double` (an `int` and a `double` operand), so the comparison is the same `int >= double` as
before, in both the 32-bit and the x64 build [C].

### 9.2 The fork branches [C]

`server/evidence/5145/fork_branch.sh` (in `C:/c5-64bit-work/5145/fork`): the commit picked without `-x`, author, author
date and message kept, committer the fork's public handle (D329); `git range-diff bc7817fc7~1..bc7817fc7 <pin>..<branch>`
`=` on both.

| Branch | Base (pin) | Head | Describe |
|---|---|---|---|
| `x64-5145-tactical-negative-floor` | x64 `d351d20b3` (`deps/dll.lock`) | `e6eba19de7f4b085421f1f5cace719aa9b6cd8b7` | `0.1b5h3-5-ge6eba19de7` |
| `i0-5145-tactical-negative-floor` | i0 `fa720bb48` (`deps/i0.lock`) | `088dd38bb5425d4328a62ff1208ab883c2ca552f` | `Release-5.5-33-g088dd38bb5` |

For beta 7's pins (5083): `git merge-tree --write-tree` of the x64 branch with `x64-5119-embarked-sight-refresh`,
`x64-5120-no-missionary-units`, `x64-5124-johnsterid-merged` and `x64-5132-net-message-guards`, and of the i0 branch with
`i0-5120-no-missionary-units`, `i0-5120-crash-stack-ebp`, `i0-5124-johnsterid-merged` and `i0-5132-net-message-guards`:
all clean; none of the eight changes `CvTacticalAI.cpp`. PUSH: 9.4.

### 9.3 Builds and the 20-turn smoke [L, 2026-12-02, workstation]

All on MC-B's GO #28122 (D121), one step at a time (`server/evidence/5145/build_5145.sh`, `smoke_5145.sh`):

- **x64**, 19:14-19:21: release-pgo of `e6eba19de` with the pin's locked profile `vp64-126d6de1a` (the 5124 recipe:
  `tools/x64-dll/build.py --src <x64-wt> --unlocked --config release-pgo --stubs <0981's deps-pgo3/stubs> --shorten`
  through `quietlock.py run`): compile 178/178 in 42.3 s, lld-link rc 0 in **306.5 s** (peak private 10.9 GB), 0
  undefined symbols, repeatability OK, narrowing 799 / 0 new, PGO 9 of 47,436 functions unmatched (0.019 %; the
  retrain warning only because the profile is the pin's); DLL
  **`30c9661fd443f35f8e6274c238fac1b1854c4edffdc19a1f10553e321740703e`** (19,138,048 B), out
  `F:/c5-64bit-work/5145/dll-pgo`, arm `F:/c5-64bit-work/5145/layout-fix/bin` (0996's `layout-pgo/bin`, server.exe
  `b8f9e18b...`, with this DLL and PDB).
- **x86 (i0)**, 19:22-19:26: release of `088dd38bb` inside the link place (0902's `build_x86.sh` through
  `server/evidence/5145/x86_rel_linkplace.py`): compile 45.9 s, LTO link 217.2 s; DLL
  **`44bc9bde116804cd793fc0abf8f6596a8230595653f185c273bd4f9240e290fb`** (13,477,376 B), copied to
  `F:/c5-64bit-work/5145/x86-fix`. Not run (9.5).
- **20-turn smoke**, 19:27-19:29: a copy of `VP55-HUGE_0350-B` (5132's copy, `87fbdfec...`) played 350 -> 370 by
  `run_server.py --load` in the fix arm: **passed**, `run_server` exit 0, 0 crashes, 590 updates, autoplay 137.2 s (a
  wall-clock indication only, D106); `CvAssert.log` only the two LEADER_WASHINGTON diplomacy-response asserts (CvGame.cpp
  6065 / 6159) that 5124's and 5132's runs of the same window had (`server/evidence/5145/smoke-fix.txt`). Pin arm: 5132's
  `smoke-pin` of the same save copy in the same layout (DLL `989308ca...` = `d351d20b3`), whose summary 5132's own
  AI-identical fix arm reproduced byte for byte (8.4), so no second pin game was run.
- **Result: no game-result difference in this window.** The fix's `final-summary.txt` is byte-identical to the pin's
  (`b78005e8...`, the file is `server/evidence/5132/smoke-final-summary-T370.txt`), and so is
  `render-events-per-turn.tsv` (`76f4b406...`); `custommods.log` differs only in the build stamp and version lines. So on
  this late-game save no tactical search in these 20 turns changed an outcome through the new floor [L]. Whether the
  changed branch was reached at all is not measured (9.5). The ticket expected a difference; its absence here does not
  show the line is inert elsewhere (other saves, war-heavy windows, other eras).

### 9.4 Push, lock values, credits [C]

Both branches pushed to the fork 2026-12-02 19:27 (`server/evidence/5145/fork_push.sh`; `git ls-remote`:
`x64-5145-tactical-negative-floor` `e6eba19de...`, `i0-5145-tactical-negative-floor` `088dd38bb...`, `master` and `x64`
unchanged at `dacbb5167`). The pull request head was checked again just before the push (`git ls-remote` of
`refs/pull/13761/head`: still `bc7817fc7`). Patch of the x64 commit: `server/evidence/5145/fork-x64-e6eba19de.patch`.
Lock values if `x64-5145-tactical-negative-floor` became the x64 pin on its own: commit
`e6eba19de7f4b085421f1f5cace719aa9b6cd8b7`, fingerprint **v1
9e57530f6fe02b0e8f0502aee0273e8d012dec626d4e3e48f88ecd1ec0293d90 493 files**
(`tools/x64-dll/src_fingerprint.py --git <clone> --commit e6eba19de`); i0 `088dd38bb`, `Release-5.5-33-g088dd38bb5`.
Beta 7's pins (5083) merge it with the other beta-7 branches cleanly (9.2). Credits for the notices: upstream pull
request #13761 and its author (CIVITAS-John), D346, named as an open pull request until upstream merges it. If upstream
changes the head before the cut, the new head is picked the same way and this section says so (ticket acceptance).
Game results: identical to the pin on the one save window run (9.3); the change is AI-only, so a later save-identity or
benchmark comparison against a pin without it may still differ, and should name whether both sides carry #13761.

### 9.5 Not verified

- No failing-first case: the change has no fault to reproduce, only a choice the AI makes. How often a search meets a
  negative floor with its best plan between N and 0.8 N is not counted (no log line names it; a count would need an
  instrumented build, one more LTO link). On the one 20-turn window run it changed no outcome (9.3).
- The 32-bit DLL built but not run in this ticket (the i0 branch carries the same line, and its file is upstream's
  pre-image, 9.1).
- No live game; the AI's play quality is the author's claim, not measured here.

Sources: the pins' and upstream's sources (read only in `C:/c5-64bit-work/5145/fork`); the run folder
`C:/c5-64bit-work/5145/runs/` and 5132's pin run `C:/c5-64bit-work/5132/runs/smoke-pin/` (not committed: they hold user
paths); `server/evidence/5145/`.

## 10. Four DLL fixes of Lua event arguments by JohnsterID: #13763, #13764, #13765, #13766 (ticket 5154)

Ticket 5154 (p7, account B, impl-5154), 2026-12-02/03, D358 (trusted author). Branch
`task-5154-johnsterid-lua-event-args`; evidence `server/evidence/5154/`. Four upstream pull requests, OPEN when taken,
opened 2026-12-02 23:35 EST, each one commit on Release-5.5 `b0bce8c2f` (author JohnsterID, author dates 2026-11-30
07:01:07/08 +1100), DLL only; fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5154/fork` as
`refs/pr/<n>` (`fork_setup.sh`, 2026-12-02 23:5x; upstream master then `8cbddf877`). Nothing was sent upstream (D344).
The pull request texts were read as data only.

**Result.** All four are taken on fork task branches for both pins (`x64-5154-lua-event-args`,
`i0-5154-lua-event-args`), authors kept; three picks equal their pull requests, #13766 differs in one context line only
(10.2). Both pins link (x64 DLL `ec101ba1...`, x86 `83fb2abf...`). Failing first on the x64 pin, fixed [L, headless]:
EventUnitCreated hands Lua the cut address of the new unit (-1882457280), and `GetUnitByID` of it returns the player's
first unit, an unrelated one (#13764); PlayerAnarchyBegins sends 1/0, so `if bBegins` says "begins" when anarchy ends
(#13766). VP's own Lua listens to none of the six events: the 20-turn smoke is byte-identical to the pin's (10.4).

### 10.1 The four, read line by line [C: `git show refs/pr/<n>` (`show_prs.sh`); the pins' sources]

How the DLL sends these events [C, both pins' `CustomMods.cpp`]: `GAMEEVENTINVOKE_HOOK` / `_VALUE` are
`CustomMods::eventHook` / `eventAccumulator(const char* szName, const char* p, ...)`. The second string of each
`GAMEEVENT_*` define is a format; `parseVariableArgs` walks it and, per letter, reads one variadic argument: `b` reads
`va_arg(vl, int)` and pushes a Lua boolean (`!!value`), `i` reads `va_arg(vl, int)` and pushes an integer, any other
letter reads a `char*` and stops. The format, not the call, decides how many arguments are read.

| PR (head) | File, line(s) on the pins | Pins | With the PR |
|---|---|---|---|
| #13763 (`ba540ed8d`) | `CustomMods.h` 1453 | `GAMEEVENT_CityFlipRecipientChance` is `"CityFlipChance", "iii"`: `CvPlayer::GetMostUnhappyCityRecipient` (`CvPlayer.cpp` 22110) raises **CityFlipChance** with three arguments (city id, player, recipient) for each possible recipient and adds the listeners' sum to that recipient's score; `CityFlipRecipientChance` is never raised | the event is raised under its own name; `CityFlipChance` (22035, two arguments) only for the choice of the revolting city |
| #13764 (`0cd54a3ff`) | `CvCity.cpp` 7146, 7176 (pre-image lines) and `CvPlayer.cpp` 8417, 8546 (`DoEventChoice`: units an event choice makes), `CvPlayer.cpp` 21782 (`DoCityRevolt`) | `EventUnitCreated` (`"iii"`) gets `pUnit` and `CityFlipped` (`"iii"`) gets `pMostUnhappyCity`, each a pointer, read back with `va_arg(vl, int)` | the unit's `GetID()` and the city's `GetID()` |
| #13765 (`b626fb296`) | `CustomMods.h` 1298 | `EspionageNotificationData` format `"iiiiiiiibiibi"` (13 letters); `CvEspionageClasses.cpp` 4530 (under `MOD_EVENTS_ESPIONAGE`) sends 7 values (city X, Y, attacking player, defending player, spy result, stolen tech, amount stolen), so arguments 8-13 are read past the call's arguments | format `"iiiiiii"`: 7 arguments; 8-13 are nil to a listener |
| #13766 (`e272c8b08`) | `CustomMods.h` 1454 | `PlayerAnarchyBegins` format `"iii"`: `CvPlayer::SetAnarchyNumTurns` (24878/24880 on the fix) sends `true`/`false`, which arrive as the numbers 1 and 0, both true in Lua | format `"ibi"`: a Lua boolean |

**#13764 on x64 [C].** Under the Microsoft x64 calling convention every variadic argument takes an 8-byte slot, and
`va_arg(vl, int)` reads the low four bytes of it. A pointer passed for an `i` letter therefore reaches Lua as the low 32
bits of the object's address, signed: on x64 the high half is cut off; on the 32-bit DLL it is the whole address. Neither
is an id: `Players[owner]:GetUnitByID(v)` / `GetCityByID(v)` with it finds nothing (or, by chance, another object), and
the value differs from machine to machine (multiplayer). The read is defined on both builds (no crash): the slot is
there. With the pull request both builds send the id (an `int`), and the hook reads exactly what was sent.

**#13765 [C].** Reading 6 slots past the 7 sent arguments reads the caller's stack beyond its outgoing arguments, on
both builds (no fault: it is mapped stack; the values are whatever lies there). `b` letters among them turn that into a
boolean. With the pull request a listener gets the 7 values and nil.

**VP's own Lua [C, the fork tree of both pins: `(1) Community Patch`, `(2) Vox Populi`, `(3a) VP - EUI Compatibility
Files`, `UI_bc1`].** No file registers a listener on any of the six events (`EventUnitCreated`, `CityFlipped`,
`CityFlipChance`, `CityFlipRecipientChance`, `EspionageNotificationData`, `PlayerAnarchyBegins`); the only near names are
`Events.SerialEventUnitCreated` listeners (an engine event, not these). So with VP alone nothing a player sees changes;
the fixes matter to mods that listen. `NewEventTables.xml` line 128 still documents EventUnitCreated's third argument as
`CvUnit* pUnit` (not changed by the pull request; a comment only).

All four change only what a Lua listener receives; nothing in the save format, the game's rules without listeners, or the
EXE's calls. `CvGameCoreDLL_Expansion2/CustomMods.h` is the same blob on both pins and upstream's pre-image
(`9d697e61e`); `CvCity.cpp` and `CvPlayer.cpp` differ from the pre-image on both pins elsewhere, and the picks apply
without a conflict (git's three-way merge).

### 10.2 The fork branches [C]

`server/evidence/5154/fork_branch.sh` (in `C:/c5-64bit-work/5154/fork`): the four commits picked in pull request order
without `-x`, author, author date and message kept, committer the fork's public handle (D329).

| Branch | Base (pin) | Head | Describe |
|---|---|---|---|
| `x64-5154-lua-event-args` | x64 `d351d20b3` (`deps/dll.lock`) | `05ccc3707dfe9599936e050bb8b0e177b1aa0088` | `0.1b5h3-8-g05ccc3707d` |
| `i0-5154-lua-event-args` | i0 `fa720bb48` (`deps/i0.lock`) | `64945a3104eb117818b89801e3b8570c79b5cfd2` | `Release-5.5-36-g64945a3104` |

`git range-diff <head>~1..<head> <branch commit>~1..<branch commit>`, one by one: `=` for #13763, #13764, #13765 on both
branches; **`!` for #13766, in one context line only**: #13763 changes line 1453 and #13766 line 1454 of `CustomMods.h`,
and git stops a cherry-pick on adjacent changed lines as a conflict, in either order. Resolved by keeping both
(`resolve_13766.py`, which refuses any other conflict shape); #13766's own `-` and `+` lines are the pull request's, only
the context line above them reads `"CityFlipRecipientChance"` (#13763's change). Upstream meets the same when it merges
both. The branch differs from its pin in the four pull requests' lines and nothing else (`git diff --stat d351d20b3
x64-5154-lua-event-args`: `CustomMods.h` 3 lines, `CvCity.cpp` 2, `CvPlayer.cpp` 3; 8 insertions, 8 deletions).

For beta 7's pins (5083): `git merge-tree --write-tree` of the x64 branch with `x64-5120-no-missionary-units`,
`x64-5124-johnsterid-merged`, `x64-5132-net-message-guards`, `x64-5145-tactical-negative-floor` (at the pin as merge
base) and with `x64-5119-embarked-sight-refresh` (cut from the older pin `126d6de1a`; at their own merge base,
`merge_5119.sh`), and of the i0 branch with `i0-5120-no-missionary-units`, `i0-5120-crash-stack-ebp`,
`i0-5124-johnsterid-merged`, `i0-5132-net-message-guards`, `i0-5145-tactical-negative-floor`: all clean. PUSH: 10.5.

### 10.3 Builds [L, 2026-12-03, workstation]

Both on MC-B's GO #28386 (D121, the link place one at a time; after impl-5153's link), `server/evidence/5154/build_5154.sh`:

- **x64**, 00:11-00:18: release-pgo of `05ccc3707` with the pin's locked profile `vp64-126d6de1a` (`tools/x64-dll/build.py
  --src <x64-wt> --unlocked --config release-pgo --stubs <0981's deps-pgo3/stubs> --shorten` through `quietlock.py run`):
  compile 178/178 in 45.4 s, lld-link rc 0 in **330.6 s** (peak private 10.9 GB), 0 undefined symbols, repeatability
  OK, narrowing 799 / 0 new, PGO 8 of 47,436 functions unmatched (0.017 %; the retrain warning only because the profile
  is the pin's); DLL **`ec101ba119425dbe9603765ec37bf84f292b9c7616bb9ca2835f2c10c5f1e238`** (19,140,608 B), out
  `F:/c5-64bit-work/5154/dll-pgo`, arm `F:/c5-64bit-work/5154/layout-fix/bin` (0996's `layout-pgo/bin`, server.exe
  `b8f9e18b...`, with this DLL and PDB; the pin arm is 0996's `layout-pgo/bin` itself, DLL `989308ca...` = `d351d20b3`).
- **x86 (i0)**, 00:19-00:23: release of `64945a310` inside the link place (0902's `build_x86.sh` through
  `server/evidence/5154/x86_rel_linkplace.py`): compile 57.6 s, LTO link 227.7 s; DLL
  **`83fb2abf1d2b58e258a7be027295536205f2c7d341923a7876e7696a76370f4b`** (13,477,376 B), copied to
  `F:/c5-64bit-work/5154/x86-fix`. Built, not run (10.6).

### 10.4 The probe and the 20-turn smoke [L, 2026-12-03, workstation, headless]

`server/evidence/5154/probe_5154.lua` (through `run_server.py --lua-probe`, `run_5154.sh probe <pin|fix> <layout bin>`)
on a copy of `VP55-HUGE_0350-B` (5132's copy, `87fbdfec...`), played 350 -> 370: it registers one logging-only listener
on each of the six events (returning nothing, so an accumulator's sum is unchanged: the server adds numeric results
only, `srv_lua.cpp` `LuaDispatch`), then makes two stimuli on the copy: `SetAnarchyNumTurns(2)` then `(0)` on one major
civ (#13766), and `DoEventChoice` of the first `EventChoice_FreeUnitClasses` row (VP: `PLAYER_EVENT_DEATH_MERCHANT_CHOICE_2`,
one caravan per city) for the major civ with the fewest cities, with the player's unit ids read before and after
(#13764). The other events are caught when the AI meets them in the 20 turns.

**Probe, pin against fix** (pin: 0996's `layout-pgo/bin`, DLL `989308ca...` = `d351d20b3`; fix: `layout-fix/bin`, DLL
`ec101ba1...`; both server.exe `b8f9e18b...`; save copy `87fbdfec...`; GO #28386; 00:23-00:29; the lines are
`server/evidence/5154/probe-lines.txt`):

| Event | Pin (failing first) | Fix |
|---|---|---|
| PlayerAnarchyBegins after `SetAnarchyNumTurns(2)` then `(0)` on player 3 (#13766) | `3, 1, 2` then `3, 0, 0`: the second argument a **number** both times, so `if bBegins then` takes the "begins" branch **at the end of anarchy too** (`begins,begins`, WRONG) | `3, true, 2` then `3, false, 0`: a boolean; `begins,ends` (CORRECT) |
| EventUnitCreated from `DoEventChoice(PLAYER_EVENT_DEATH_MERCHANT_CHOICE_2)` (id 58) for player 3 (9 cities; the choice made one caravan, unit id **524851**) (#13764) | third argument **-1882457280** (`0x8fcbfb40`, divisible by 16 as a heap address is): not the new unit's id; and `Players[3]:GetUnitByID(-1882457280)` returns **another unit, a UNIT_GREAT_WAR_INFANTRY at 98,43**, so a listener would act on the wrong unit | third argument **524851** (`0x00080233`); `GetUnitByID` returns the new UNIT_CARAVAN at 107,37 (CORRECT) |

So the x64 pin hands a listener the low 32 bits of the `CvUnit` address [L: the value is not an id and is 16-aligned;
[C] for "low 32 bits": `va_arg(vl, int)` of a pointer slot, 10.1]. Why the lookup found another unit [C,
`CvLuaPlayer::lGetUnitByID`, `CvLuaPlayer.cpp` 11295 on the x64 pin]: `getUnit(id)` looks the exact id up (no unit has
it), and the binding then treats any id below 1000 as a sequential index ("sometimes Lua unit IDs are actually sequential
indices"): an id of 0 or less returns `firstUnit`, the player's first unit. Whenever bit 31 of the address is set, as
here, the cut value is negative, so a listener that looks the unit up gets the player's first unit instead of nil; a
cut value from 1 to 999 would give the n-th unit, and one of 1000 or more gives nil. `lGetCityByID` (11187) has the same fallback
[C], so a `CityFlipped` listener on the x64 pin that looks the city up with a negative cut value gets the owner's first
city (usually its capital), not the revolting one [I: no `CityFlipped` was raised in these runs]. Both runs: `run_server` exit 0, 0 crashes, `CvAssert.log`
only the two LEADER_WASHINGTON diplomacy-response asserts (CvGame.cpp 6065 / 6159) that 5124's, 5132's and 5145's runs of
this window had. The natural events: no `CityFlipped` and no `EspionageNotificationData` in either run's 20 turns;
`CityFlipChance` from turn 367 on in both (the cap of 25 logged lines was reached by two-argument calls); the
three-argument recipient calls are counted in the second pair below.

**Second pair** (00:31-00:37, the same arms and save, `RUNTAG=b`; the probe then counts calls per event and number of
arguments and logs the totals at the first `PlayerDoTurn` of each game turn): the two stimuli gave the same lines as the
first pair, and at turn 370 both arms had `PlayerAnarchyBegins/3=2 EventUnitCreated/3=1 CityFlipChance/2=36`, nothing
else. So in these 20 turns no recipient call was made (on the pin it would have shown as `CityFlipChance/3`; on the fix as
`CityFlipRecipientChance/3`), and no `CityFlipped` or `EspionageNotificationData`: #13763 and #13765 stay [C] (10.1)
on this window. The listeners themselves changed nothing they could: the counts are equal in both arms.

**20-turn smoke**, 00:32-00:37, the fix arm without the probe (`run_5154.sh smoke fix`, 5132's smoke flags exactly):
**passed**, `run_server` exit 0, 0 crashes, 590 updates, turn loop 134.7 s (a wall-clock indication only, D106);
`CvAssert.log` only the two known asserts. Pin arm: 5132's `smoke-pin` of the same save copy in the same layout (DLL
`989308ca...`), as 5145 used it, so no second pin game. **The fix's `final-summary.txt` is byte-identical to the pin's**
(`b78005e8...`; the file is `server/evidence/5132/smoke-final-summary-T370.txt`), and so is
`render-events-per-turn.tsv` (`76f4b406...`): as expected, since nothing listens to these events in this run [L].
Extracts: `server/evidence/5154/probe-lines.txt`, `smoke-fix.txt` (`collect.sh`).

### 10.5 Push, lock values, credits [C]

Both branches pushed to the fork 2026-12-03 00:38 (`server/evidence/5154/fork_push.sh`; `git ls-remote`:
`x64-5154-lua-event-args` `05ccc3707...`, `i0-5154-lua-event-args` `64945a310...`, `master` and `x64` unchanged at
`dacbb5167`). The pull request heads were checked again just before the push (`git ls-remote` of
`refs/pull/1376{3,4,5,6}/head`: unchanged). Patch of the x64 branch's four commits:
`server/evidence/5154/fork-x64-05ccc3707.patch`. Lock values if `x64-5154-lua-event-args` became the x64 pin on its own:
commit `05ccc3707dfe9599936e050bb8b0e177b1aa0088`, fingerprint **v1
54bf41fd8dfee6b160239fe378cad4afd1c395930beb0616652f7468e488144c 493 files** (`tools/x64-dll/src_fingerprint.py --git
<clone> --commit 05ccc3707`); i0 `64945a310`, `Release-5.5-36-g64945a3104`. Beta 7's pins (5083) merge it with the other
beta-7 branches cleanly (10.2). Credits for the notices: upstream pull requests #13763, #13764, #13765 and #13766 and
their author (JohnsterID), D346, named as open pull requests until upstream merges them. If upstream changes a head
before the cut, the new head is picked the same way and this section says so. Game results: identical to the pin on the
one window run (10.4); the change alters only what a Lua listener receives, so a game with a mod that listens to one of
the six events can differ, by design.

### 10.6 Not verified

- `CityFlipRecipientChance` / the pin's three-argument `CityFlipChance` (#13763), `CityFlipped` (#13764's city half) and
  `EspionageNotificationData` (#13765) were not raised in the 20-turn window (10.4, second pair); they rest on the
  reading [C] of 10.1. No Lua binding reaches `DoCityRevolt` or `GetMostUnhappyCityRecipient` to force them.
- The 32-bit DLL built but not run in this ticket (the i0 branch carries the same lines; on 32 bits #13764's value is the
  whole address, not a cut one, and still no id).
- No live game (EXE + server): the product passes the DLL's GameEvents arguments to the EXE's Lua through the proxy's
  Lua bridge as the same typed values (`SrvArgs`/remote args), so the effect a mod sees there is expected to be the same
  [I].
- That the pin's 6 extra `EspionageNotificationData` slots never fault is [C] by reading (stack memory of the caller),
  not exercised.

Sources: the pins' and upstream's sources (read only in `C:/c5-64bit-work/5154/fork`); the run folders
`C:/c5-64bit-work/5154/runs/` (not committed: they hold user paths) and 5132's pin run
`C:/c5-64bit-work/5132/runs/smoke-pin/`; `server/evidence/5154/`.

## 11. #13778: a culture bomb with no receiving city (ticket 5214)

Ticket 5214 (p8, account B), 2026-12-04, D358 (trusted author). Branch `task-5214-culture-bomb-no-city`; evidence
`server/evidence/5214/` (scripts and logs). Upstream pull request #13778 (CIVITAS-John), OPEN when taken, opened
2026-12-04 13:27 EST, fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5214/fork` as
`up/pr13778` (`fetch.sh`, 2026-12-04 14:0x EST): head `6e6002e42eb837a564d3d893870f73566e0c7e71`, one commit ("Skip
culture bombs when there is no city to receive the tiles", author John Chen, author date 2026-12-04 12:26:49 -0600),
`CvUnit.cpp` +3 only. Nothing was sent upstream (D344).

### 11.1 The fault, read [C: the beta 7 x64 pin's `CvUnit.cpp` and `CvCity.cpp`, `readfn.sh`]

`CvUnit::PerformCultureBomb(iRadius)` picks the city that receives the bombed plots: the plot's owning city when the unit
stands on its own territory, else the nearest of the player's cities, else the capital. With none of these (a player with
no city) `pBestCity` stays NULL. The `doInstantYield` call is guarded, but the plot loop then runs
`pLoopPlot->setOwner(getOwner(), pBestCity->GetID())` unguarded (x64 pin line 12811): a NULL dereference, the DLL stops
the game, at the first plot that changes owner. The `ChangeNumTimesCultureBombed` line after the loop is guarded. The
fix returns right after the capital fallback when `pBestCity` is NULL, so a bomb with no receiver does nothing.
Callers [C]: `CvUnit::DoCultureBomb` (the unit's culture bomb mission; it applies the cooldown before the call, so with the
fix the cooldown is still spent), the improvement-build path (`CvUnit.cpp` ~13502, an improvement with
`CultureBombRadius`, e.g. a citadel built by a Great General), and city founding (`CvCity.cpp` 634, after the new city
owns its plot, so it always finds a city). Which game situation reaches the first two with no city (a player whose last
city was just lost while a unit acts, or a mod) is [I]; not reproduced in this ticket.

### 11.2 The fork branches [C, `pick.sh`, log `pick.log`]

Picked in memory (`git merge-tree` with the commit's parent as base, `git commit-tree`; 5097's method): author, date and
message kept, committer the handle (`C:/c5-64bit-work/keep/fork-author.txt`), no cherry-pick line; every pick's
`patch-id --stable` equals upstream's (`00426ae5353c`), +3 in `CvUnit.cpp`, no conflict on any base:

| fork branch | commit | base |
|---|---|---|
| `x64-5214-culture-bomb-no-city` | `35ed84e905ec43aec2e0ae193f512032cb36c9cf` | beta 7's `x64-vp55-0.1b7` `9455eae6c` (5083's clone) |
| `i0-5214-culture-bomb-no-city` | `74b8a6bf1ac0e094bdf27539b263ffb32f58fc93` | beta 7's `i0-vp55-0.1b7` `ded1ba2c5` (5083's clone) |
| `x64-5214-culture-bomb-no-city-0960` | `496cba85a03f134c0dc9c1a08dd1cbd1f52fe323` | 0960's `x64-0960-pin-move` `1e0c8d013` |
| `i0-5214-culture-bomb-no-city-0960` | `577716785dd45884755fea7b94d9170a31bacdf3` | 0960's `i0-0960-pin-move` `bcbb674b1` |

Each branch is its base plus the one commit, so the take (5083) and 0960 take it by fast-forward. Beta 7's pin
branches and 0960's heads were local only (not on the fork's remote at 2026-12-04 14:0x): the pushes carry their commits
to the fork as ancestors of the new branches. All four pushed 2026-12-04 14:1x EST (`push.sh`, `push.log`; `git
ls-remote` shows the four heads above); no existing branch was changed.

### 11.3 Compile checks without LTO [L, 2026-12-04, workstation, through `quietlock.py run`, `compile.sh`]

- x64 beta 7 pick, `build.py --unlocked --config fast --shorten --stubs keep/pins-5.5-a98c277ed/deps-x64-release/stubs`:
  exit 0, 0 errors, 0 unresolved; narrowing gate 799 unique sites, baseline 808, 0 new; compile 90 s, link 3.4 s; DLL
  16,299,008 B, SHA-256 `3bb46e70ffe757d6eb151a456d8d09cd33780946c6fea038494ea911aff32f3d` (14:08-14:11).
- i0 beta 7 pick, `server/evidence/0902/build_x86.sh <tree> debug`: exit 0; cpps 174 s, link 4.6 s; DLL 22,149,120 B,
  SHA-256 `5857cb6b54693d53f7460c278e38a76a1fe0e968125c995cca761dfdf5022f19`.

The release (LTO, PGO) DLLs are the take's and 0960's builds (D121).

### 11.4 The 0960 pair's compile checks [L, 2026-12-04 14:1x, workstation, same commands]

- x64 `-0960` (fast, `--shorten`): exit 0, 0 errors, 0 unresolved; narrowing 799 sites, 0 new; compile 81 s; DLL
  16,290,816 B, SHA-256 `7d213b72c2d70832c63bf38cb15d52a6d44bd6d705a0f2245a20b0cd4b0a3544`.
- i0 `-0960` (debug): exit 0; cpps 78 s, link 3.7 s; DLL 22,155,264 B, SHA-256
  `7c4b1700e999986da6aa25cb0ff7ca82c9a2f85fe04d3e980b9a3eeecde732d2`.

The filtered lines of all four build logs: `server/evidence/5214/compile-summary.txt`. 0960 held its last link (its PGO
profile is bound to the head) until these commits were known, 2026-12-04 14:1x.

### 11.5 Credits and upstream tracking

For the patch notes (the take's `PATCH-NOTES.md` "Thanks" line, D346): CIVITAS-John (#13761, #13778), where the line now
reads "CIVITAS-John (#13761)". Text for the fixes list: "A culture bomb by a player with no city no longer stops the game
(upstream #13778, CIVITAS-John)." Named as an open pull request until upstream merges it; if it merges in another form,
master's form replaces this pick at the next pin change (ticket acceptance).

### 11.6 Not verified

- No failing-first case: the no-city culture bomb was not reproduced headless or live; the fault and the fix rest on
  the reading of 11.1 [C].
- Neither DLL was run; only compiled and linked (11.3, 11.4). The 3 lines are upstream's exactly (patch ids, 11.2).

## 12. #13779: a nuclear blast over an empty area leaves fallout again (ticket 5217)

Ticket 5217 (p6, account B), 2026-12-04, D358 (trusted author). Branch `task-5217-nuke-fallout-empty-area`; evidence
`server/evidence/5217/` (scripts and logs). Upstream pull request #13779 (CIVITAS-John), OPEN when taken, opened
2026-12-04 13:50 EST, fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5217/fork` of 0960's
fork copy as `up/pr13779` (`fetch.sh`, `fetch.log`, 2026-12-04 14:3x EST): head `9621893dfc3858f20eb09cf8171296ba5228c1c1`,
one commit ("Restore fallout when nuclear blasts hit empty areas", author John Chen, author date 2026-12-04 12:49:54
-0600), `CvUnitCombat.cpp` +4 -6 only. For 0960's pins only, not beta 7 (cut 2026-12-04; not a crash fix). Nothing was
sent upstream (D344).

### 12.1 The regression, read [C: 0960's x64 pin head `496cba85a`, `readfn.sh`, `readfn.log`]

`CvUnitCombat::ApplyNuclearExplosionDamage(array, count, attacker, plot, level)` does three things in order: damages
the units in the array, then runs the terrain pass over every plot within `NUKE_BLAST_RADIUS` (2) of the target (the
target plot always, other plots with `NUKE_FALLOUT_PROB` 50 %: land plots without a city get the `NUKE_FEATURE`
fallout feature and their improvement pillaged; with `GLOBAL_NUKES_MELT_ICE`, ice is removed), then damages the cities
in the array. The terrain pass does not read the array.

- Stock and VP before 5.5: the plot form `ApplyNuclearExplosionDamage(plot, level)` filled a fixed
  `kDamageMembers[MAX_NUKE_DAMAGE_MEMBERS]` (64) and always called the array form; `ResolveNuclearCombat` (a unit's
  nuke) always called it with the combat info's members. Fallout fell whether or not anything stood in the blast.
- Upstream #13640 (JohnsterID, "Damage every unit and city in a nuclear blast, not only the first 32", commit
  `871c6f979`, 2026-11-24, in tag `Release-5.5`) sized the members by `CountNuclearExplosionVictims` (units plus
  cities in the blast radius) in a `std::vector`, and, to avoid `&v[0]` on an empty vector, returned early in the plot
  form (`if (vDamageMembers.empty()) return 0;`) and added `!vDamageMembers.empty() &&` before the call in
  `ResolveNuclearCombat`. With no unit and no city within 2 plots the array form is never called, so the terrain pass
  never runs: no fallout, no pillage, no ice melt. Every VP 5.5 build carries it, so beta 7's pins and 0960's heads do
  [C: tag containment, `readfn.log`].
- #13779 passes NULL and 0 instead of returning: `pkDamageMembers = v.empty() ? NULL : &v[0]`, generation only when
  non-NULL, and the array form always called; in `ResolveNuclearCombat` the `!empty() &&` guard is replaced by the
  same NULL. With 0 members both member loops of the array form do nothing, the terrain pass runs, and it returns 0, so
  the achievement branch (`> 0`) behaves as before.

Callers [C]: `ResolveNuclearCombat` (an atomic bomb or nuclear missile strike), `CvPlot::NukeExplosion` (`CvPlot.cpp`
836, Lua `Plot:NukeExplosion`), and the nuclear plant meltdown (`CvCity.cpp` 32155, at the city's own plot, so the
city is always a victim and the meltdown was never affected). Affected in play: a nuke, or a Lua nuke, aimed where no
unit and no city stands within 2 plots.

### 12.2 The fork branches [C, `pick.sh`, `pick.log`, `mergecheck.sh`, `mergecheck.log`]

Picked in memory (5214's method, 11.2): author, date and message kept, committer the handle, no cherry-pick line; each
pick's `patch-id --stable` equals upstream's (`e2c0ccc4bb02`), +4 -6 in `CvUnitCombat.cpp`, no conflict. 0960's
`CvUnitCombat.cpp` differs from #13779's parent only in `AttackAir` (the submarine strike hunk, 16+ 1-), far from the
picked lines.

| fork branch | commit | base |
|---|---|---|
| `x64-5217-nuke-fallout-empty-area` | `e52cc6540e69730972e738fde4252a1913360424` | 0960's `x64-0960-pin-move` `496cba85a` (carries 5214's 0960 pick) |
| `i0-5217-nuke-fallout-empty-area` | `91b71e458089f9d661794cc2ccdca86a6bed9e70` | 0960's `i0-0960-pin-move` `577716785` (carries 5214's 0960 pick) |

Each branch is its base plus the one commit, so 0960 takes it by fast-forward. Merge-tree against the fork's other
pick branches of the same flavour (0918, 5119, 5120, 5132, 5145, 5154): clean for all; `i0-growth-fixes` conflicts
with 0960's head already without the pick and touches no file of it (`mergecheck.log`). Pushed: 12.3.

### 12.3 Push and hand-over [C, `push.sh`, `push.log`]

Both pushed 2026-12-04 14:4x EST by URL under new names (`git ls-remote` shows the two heads of 12.2); no existing
branch was changed. The hashes went to impl-0960 at 14:4x, before its link 2/3 (the PGO profile is bound to the x64
head, so a pick has to land before the instrumented link, not only before 3/3); impl-0960 held that link for them.

### 12.4 Compile checks without LTO [L, 2026-12-04, workstation, through `quietlock.py run`, `compile.sh`, `compile_both.sh`]

Started only while no 5083 or 5097 heavy job was listed (the ticket's brief); logs filtered into `compile-summary.txt`.

- x64 `e52cc6540`, `build.py --unlocked --config fast --shorten --stubs keep/pins-5.5-a98c277ed/deps-x64-release/stubs`
  (11.3's command): exit 0, 0 errors, 0 unresolved; narrowing gate 799 unique sites, baseline 808, 0 new; compile 135 s,
  link 1.7 s; DLL 16,290,816 B, SHA-256 `4879159e84bbb329a56680e4b78d05e69686615bb83b35c9aade2c6c7b1728cb` (14:45-14:49).
- i0 `91b71e458`: the debug check was not run (a 5097 heavy game instance stayed listed from 14:47 past 14:57). In its
  place, 0960's own i0 release build of the same commit (impl-0960's report, 2026-12-04 14:43-14:51 EST):
  `build_vp_clang.py --config release` (clang-cl, LTO) rc 0, 0 warnings, compile 85 s, link 365 s; DLL 13,481,984 B,
  SHA-256 `020f32cc8ab67b47af389efea5d4e8d45f263aa8a0bb42b54d1271890886ed9b`, version "Release-5.5-42-g91b71e4580 Clean".
  The picked lines have no debug-only code, so the release compile covers them [I for the debug configuration].

The release (LTO, PGO) DLLs are 0960's builds (D121).

### 12.5 The headless check: a source-level argument instead

The acceptance asks for a headless nuke on an empty area, or a source-level argument. The argument (12.1) is used: the
fallout code is untouched by #13640 and #13779, and the only change is whether the array form is reached when the
victim count is 0, which the reading shows directly on both pins (same file content apart from `AttackAir`). A headless
check would need a game with a nuke-capable unit or Lua `Plot:NukeExplosion` on a test copy (no copy started in this
ticket); the cheapest form [I, not run]: on a headless save, `Map.GetPlot(x, y):NukeExplosion(1)` (binding
`CvLuaPlot::lNukeExplosion` -> `CvPlot::nukeExplosion(int, CvUnit*)` -> the plot form, `readlua.log`) at a land plot
with no unit or city within 2 plots and no nuke-immune feature, then `GetFeatureType()` of the target plot is the
fallout feature on the pick and unchanged on the pin (the target plot does not roll `NUKE_FALLOUT_PROB`: it always
takes fallout when the pass runs).

### 12.6 Credits and upstream tracking

For the patch notes of the release that carries 0960 (the "Thanks" line, D346): CIVITAS-John (#13761, #13778, #13779).
Text for the fixes list: "A nuclear strike on an area with no units or cities leaves fallout again (upstream #13779,
CIVITAS-John)." Named as an open pull request until upstream merges it; if it merges in another form, master's form
replaces this pick at the next pin change (ticket acceptance).

### 12.7 Not verified

- No failing-first case and no run of the fixed DLL: neither a nuke nor `Plot:NukeExplosion` was run on the pin or the
  pick (12.5); the regression and the fix rest on the reading of 12.1 [C].
- Beta 7 carries the regression (it is VP 5.5) and does not get this pick (the ticket's scope).
- The i0 debug configuration of the pick was not built (12.4); i0 rests on 0960's release build of the same commit.

## 13. Four fixes by CIVITAS-John: #13798, #13799, #13800, #13801, and #13804 (ticket 5286)

Ticket 5286 (p6, account B, impl-5286), 2026-12-06, D358 (trusted author; flagged by the fork watcher 21:48). Branch
`task-5286-upstream-13798-13801`; evidence `server/evidence/5286/` (scripts and their `.log` files). For the next pin
batch after 5277, not a hotfix. Nothing was sent upstream (D344). All four were OPEN upstream (VoxPopuliTeam/Vox-Populi)
when taken, each one commit on upstream master `525c91ea3`, author John Chen, fetched read only
into the ticket's own `--shared` clone `C:/c5-64bit-work/5286/fork` as `up/pr<n>` (`fetch.sh`, 2026-12-06 22:0x EST):

| PR | head | author date | files | what it fixes |
|---|---|---|---|---|
| #13798 | `d661b536aaf41857f09137d9a29e0d308212437f` | 2026-12-06 03:10:11 -0600 | CvPolicyAI.cpp, CvPolicyClasses.cpp/.h, CvWorldBuilderMapLoader.cpp, Lua/CvLuaPlayer.cpp (+35 -26) | every first ideology adoption gets the `PolicyGEorGM` trait reward and the `PlayerAdoptPolicyBranch` Lua hook |
| #13799 | `e3337180a553c880eb715b266ee34d232316301f` | 2026-12-06 12:11:30 -0600 | CvGlobals.cpp (+5 -3) | the crash handler's stack scan reads no SIB byte outside the checked candidate (follow-up to #13754) |
| #13800 | `23a32866180f2aa563b073973742fe91290effda` | 2026-12-06 12:11:30 -0600 | CvDllDatabaseUtility.cpp (+32 -3) | a foreign key `REFERENCES Parent` without a column no longer crashes the DLL-side check of #13791 |
| #13801 | `c218885d2d3b815b777538922b72247ebda9a7ab` | 2026-12-06 12:11:31 -0600 | CvUnit.cpp/.h (+16 -23) | setXY removes the old plot's sight before the embark flip (follow-up to #13740) |

### 13.1 The four, read line by line [C: `git show up/pr<n>` (`show.log`); both pins' sources (`readfn.sh`)]

- **#13798.** On both pins only `CvPolicyAI::DoChooseIdeology`'s own scoring pick (x64 pin `CvPolicyAI.cpp` 601-621) runs
  `doPolicyGEorGM` and `PlayerAdoptPolicyBranch` after `SetPolicyBranchUnlocked`; its two other exits (a vassal takes its
  master's ideology, 326; a team follows its leader, 384), the human choice (`CvDllNetMessageHandler.cpp` 998) and the
  forced vassal ideology of `CvPlayer::ChooseIdeology` (`CvPlayer.cpp` 11525 at x64) unlock the branch without either. The PR moves both into
  `CvPlayerPolicies::SetPolicyBranchUnlocked` behind a new last parameter `bApplyAdoptionEffects = true`, applied after
  the function's bookkeeping when the call actually unlocks an ideology (`IsPurchaseByLevel`), is not a revolution and
  `GetTurnIdeologyAdopted() == -1` (read before the same function sets the turn, x64 5360-5369). The WorldBuilder preset
  and Lua `Player:SetPolicyBranchUnlocked` pass `false` (behaviour kept); `LogBranchChoice` moves before the unlock in
  all three AI exits (log only). The pins' other callers [C]: `CvPlayer::doAdoptPolicy` (x64 24800) unlocks the branch of
  a policy already adoptable, so an ideology branch is unlocked already and nothing fires twice; `DoUnlockPolicyBranch`
  (CvPolicyClasses.cpp 5125) never reaches an ideology (`CanUnlockPolicyBranch` refuses `IsPurchaseByLevel`, 5181);
  `SwitchIdeology` (5597-5598) passes `bRevolution` true and keeps its own hook (5612). Game results change where an AI
  vassal, an AI team follower or a human takes a first ideology and has a `PolicyGEorGM` trait, or a Lua listener of
  `PlayerAdoptPolicyBranch` acts [I: by the reading].
- **#13799.** i0 only. The i0 pin carries #13754's `ModRmOperandLength` (CvGlobals.cpp 2882): for a two-byte `FF /2`
  candidate ending at the return address, a ModRM with `rm == 4` makes it read the SIB byte at the return address itself,
  one byte past the bytes `IsPrecededByCall` checked. The PR passes the bytes left and rejects such a candidate. The x64
  pin has no #13754 (5120, section 5): its `IsPrecededByCall` (x64 `CvGlobals.cpp` 2893) reads only `addr[-7]` to
  `addr[-1]`, so the fault does not exist there, and the PR conflicts with it (`inspect.log`).
- **#13800.** Not taken on either pin: it fixes the DLL-side `ValidateFKConstraints` that upstream #13791 (merged
  upstream as `116f36e50`, after Release-5.5) added to `CvDllDatabaseUtility.cpp`; neither pin carries #13791
  (`mapParentCopies` 0 hits on both) and both still call the database library's own `DB.ValidateFKConstraints()`
  (`CvDllDatabaseUtility.cpp` 550). The PR conflicts on both pins for that reason. The x64 rewrite of that library already
  resolves an implicit parent key (`tools/x64-dll/cvgamedatabase/src/Connection.cpp` 656-665: `bParentColumnGiven`, else
  `PrimaryKeyColumn`) [C]; the 32-bit pin uses the closed library, not read here. When a later pin takes #13791, #13800
  goes with it. (2026-12-08, ticket 5370: #13800 was merged upstream on 2026-12-07 as `fe63214d3`, and #13817 builds on
  it; section 16.)
- **#13801.** Applies to both pins, which carry #13740's setXY hunk (5119; `bFlipEmbarked` 2 hits each). With #13740 the
  flip is done at the top of `setXY` with the sight re-applied at the OLD plot in the NEW range; a water-to-land move
  thus puts a land unit's range-2 sight on the old water plot for a moment, which leaves no visibility count behind but
  REVEALS the plots it reaches. The PR computes `bFlipEmbarked` and `bDestinationEmbarked` up front, flips after the old
  plot's `changeAdjacentSight(..., false, ...)` (x64 branch 20653-20671), and gives `CheckWithdrawal` /
  `GetWithdrawChance` an attacker-moves argument so the civilian withdrawal check in between still compares the
  attacker's speed in its arrival state (default -1 = the old behaviour for every other caller: `CvUnitCombat.cpp` 3553,
  Lua `GetWithdrawChance`). #13740's `setPromotionActive` hunk stays. VP64 code between the old and the new flip site on
  the x64 pin [C]: `setEmbarked` calls `VP64Danger::UnitEvent(this)` (`VP64_SPEED_DANGER`), which bumps the danger epoch
  of `plot()`, still the old plot at the new site (m_iX changes after it), as before; `VP64Danger::UnitMove(old, new)`
  follows; nothing reads danger in between. No `#line` directive in any touched file on the pin or in 5277's two
  packages.
- **#13804** (added to the ticket 2026-12-06 22:3x; author schnetziomi5, not on the trusted list, the owner's yes;
  head `02551f4aba52a9de382d75873a19140ad26cf51c`, one commit "Initialise the holy city coordinates of pantheons",
  author Daniel, 2026-12-07 02:12:47 +0100, `CvReligionClasses.cpp` +2: `m_iHolyCityX(-1)`,
  `m_iHolyCityY(-1)` in the initialiser list of `CvReligion(ReligionTypes, PlayerTypes, CvCity*, bool)`, which
  `FoundPantheon` calls with a NULL city, so a pantheon kept uninitialised coordinates that are saved). **Already on both
  pins, nothing to take** [C, `inspect13804.sh`, `inspect13804.log`]: the project's own commit `4df58e43b` ("Initialise
  a pantheon's holy-city coordinates", 2026-11-17) added the same two lines in the same place on the pin line; the PR
  merges onto either pin to a tree equal to the pin's own (x64 tree `9b04689c0`, i0 `89638df2e`), so a pick would be an
  empty commit. Upstream master still lacks them. When upstream merges #13804, the next pin change takes it without a
  conflict. Re-checked on the x64 pin `b2690b0e1` and every pending take branch by ticket 5345 (section 15, 2026-12-07):
  still already in.

### 13.2 The fork branches [C, `pick.sh`, `pick.log`]

Picked in memory (5214's method, 11.2): author, author date and message kept, committer the handle
(`C:/c5-64bit-work/keep/fork-author.txt`), no cherry-pick line; every pick's `patch-id --stable` equals upstream's
(#13798 `d5a352275ed6`, #13799 `507211ceda09`, #13801 `2669d931a5d4`); no conflict. Upstream order kept.

| fork branch | head | base | picks |
|---|---|---|---|
| `take/upstream-13798-13801-x64` | `5d0bcbbce454e915c65e7ed205ac7eac86404b86` (Release-5.5-83-g5d0bcbbce4) | the x64 pin `bc9f5dde3` | #13798 `6167dcd9d`, #13801 `5d0bcbbce` |
| `take/upstream-13798-13801-i0` | `dbd86bffeab628b8ea1c7e7c67a68f5c610cefb4` (Release-5.5-59-gdbd86bffea) | the i0 pin `536ab00f1` | #13798 `a2475b665`, #13799 `83e7c785e`, #13801 `dbd86bffe` |

Each branch is its pin plus the picks, so the next pin batch takes it by fast-forward or a pick of the range. The x64
branch merges cleanly (`git merge-tree`) with 5277's two packages `perf/speed-trade-55` `1ae1b885f` and `perf/speed-p4-55`
`ab766767e`. Each PR alone onto each pin and onto each package (`inspect.log`): #13798 and #13801 clean everywhere,
#13799 clean on i0 only, #13800 conflicts everywhere (13.1). Onto 5277's new x64 pin `b2690b0e1`
(`x64-0562-on-0.1b7`, a descendant of `bc9f5dde3`; 2026-12-06 23:3x) both x64 picks apply cleanly in order
(`onto5277.sh`, `onto5277.log`), so the next pin batch can pick the two commits onto it (done 2026-12-07: 13.5 is the
current x64 take).

Both pushed to the fork by URL as new names, 2026-12-06 22:3x EST (`push.sh`, `push.log`: `git ls-remote` shows the two
heads above; no existing branch changed). Every fork commit reads author John Chen, committer the fork handle
identity of `C:/c5-64bit-work/keep/fork-author.txt` (MC #34326, D329; `idcheck.log`).

### 13.3 Compile checks without LTO [L, 2026-12-06 22:31-22:34 EST, workstation, plain GAP #34327-#34354, `compile.sh`]

- x64 `5d0bcbbce`, `build.py --unlocked --config fast --shorten --stubs <copy of 0960's r2 deps-pgo/stubs>`: exit 0, compile
  and link 138 s; narrowing gate 799 unique sites, baseline 808, 0 new; DLL 16,287,232 B, SHA-256
  `9ab6ea2980a1a20217cb3434e7c077cc42c30286713feb6ede41e858a7bf7556`.
- i0 `dbd86bffe`, `server/evidence/0902/build_x86.sh <tree> debug`: exit 0, cpps 28 s, link 1.4 s; DLL 22,162,432 B, SHA-256
  `bd9e4eb607a1bdb7071fa239193034e967541340b129679c0abe632d5ea14145`.

Lines: `compile-summary.txt`, `gap1.log`.

### 13.4 The embarked-sight probes [L, headless, workstation]

Two probes through `probe.sh` (run_server.py `--lua-probe`, Continents Standard fixed seed 1001/2002, Release-5.5 test
database, turns 0 -> 4, about 8 s each; pin and take arms pick the same sites because the probe runs before turn 1):
5119's `probe_5119.lua` (A, B: #13740's leak cases; CA, CB, CJ: controls; leaked plots at three later reads), and
`probe_5286.lua` for #13801: a Warrior with `PROMOTION_EMBARKATION` made at a far sea plot, `Unit:Embark()` there, `SetXY`
sea -> sea to `Wd` beside a flat unseen land plot `Ld` (embarked, range 1), then **D**: `SetXY` to `Ld` (the water-to-land
flip), or **CD**: `SetXY` to another sea plot `Wd2` (no flip). Counted at once: flat plots (no hills, no mountain) within 5
of the land plot, 3 or more from it, that the team has revealed, after minus before the last move. CD is not a zero
control: its last move ends at `Wd2`, whose own ring 1 reaches plots 3 from the land plot; it is read as "equal on both
arms".

| Run | DLL | 5119: A, B, CA, CB, CJ (each read) | #13801: D | CD | Case errors |
|---|---|---|---|---|---|
| pin, 2026-12-06 22:34 | 0960's release-pgo `34333393...` (pin `bc9f5dde3`) | 0, 0, 0, 0, 0 (reads 1-3) | **5** (`7,3 8,3 9,3 7,4 6,5`: all 3 from `Ld` 9,6 and 2 from `Wd` 8,5) | 2 | 0 |
| take, 2026-12-06 22:46 | the x64 take's fast DLL `9ab6ea29...` (13.3) in a copy of the same layout | 0, 0, 0, 0, 0 (reads 1-3) | **0** | 2 (the same three plots as the pin's) | 0 |

The fast configuration is the functional one (D107; same source, no LTO or PGO); the same server.exe `ee255619` in both.
**#13740's leak stays fixed with #13801** (A and B 0 on the take as on the pin), and #13801's case reproduces on the pin
and is gone on the take: on the pin the land range-2 sight #13740 puts on the old water plot for a moment reveals five
plots of ring 2 of `Wd` that the unit cannot see from `Ld`; on the take none. Files: `probe5119-pin.txt`,
`probe5286-pin.txt`, `probe5119-takefast.txt`, `probe5286-takefast.txt`, `gap2.log`.

### 13.5 The x64 take on 5277's pin `b2690b0e1` [C, `repick.sh`, `repick.log`, `push2.sh`, `push2.log`; 2026-12-07 07:2x EST, impl-5286a]

Ticket 5277 (merged on main 2026-12-07, `01740d305`) moved the x64 pin from `bc9f5dde3` to `b2690b0e1` (bc9f5dde3 +
`perf/speed-trade-55` + `perf/speed-p4-55`, profile `vp64-b2690b0e1`); the i0 pin stayed `536ab00f1`, so
`take/upstream-13798-13801-i0` (`dbd86bffe`) is the i0 take as pushed. The five PR heads, fetched again read only at
07:2x, were unchanged (13 table). The same two upstream commits were picked onto `b2690b0e1` by 13.2's method (author,
author date, message kept; committer the handle; no cherry-pick line; patch ids equal upstream's, #13798 `d5a352275ed6`,
#13801 `2669d931a5d4`); no conflict, and the changed lines equal the first x64 take's line for line:

| fork branch | head | base | picks |
|---|---|---|---|
| `take/upstream-13798-13801-x64-b2690b0e1` | `d039a002524cfb919e8b5b662a8b0accdb869dfc` (Release-5.5-85-gd039a00252) | the x64 pin `b2690b0e1` | #13798 `71d344e7b`, #13801 `d039a0025` |

Pushed by URL as a new name (no existing branch changed). **This branch, not `take/upstream-13798-13801-x64`
(`5d0bcbbce`, on the old pin), is the x64 take for the next pin batch**; the old one stays as the record of 13.2-13.4.

### 13.6 Release builds (LTO) [L, 2026-12-07 08:02-08:11 EST, workstation, desk 0136 LTO #34839-#34851, `build.sh`, `lto.sh`]

| arm | source | command | time | DLL |
|---|---|---|---|---|
| x64 | `d039a0025` (13.5) | `tools/x64-dll/build.py --unlocked --config release-pgo --shorten`, deps/dll.lock's profile `vp64-b2690b0e1` (sha256 `163e9654...`), 5277's stubs `C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs`, 12 marker defines as 5277's | 5 min 23 s, exit 0 | 19,413,504 B, SHA-256 `ebfc6a8190dce66f635b55f042bb89052b4cde04ead00527ffad84ccbf81d6df` |
| x86 | `dbd86bffe` (13.2) | `server/evidence/0902/build_x86.sh <tree> release` in the link place (`x86_rel_linkplace.py`) | 3 min 50 s (link 186 s), exit 0 | 13,485,568 B, SHA-256 `a361482747dbec632e85b46ac2bb4f3d27358bce44469c37a325528d176a808e` |

- PGO: 5 of 47492 profile functions unmatched (hash mismatch 2, missing 3; 0.011 %, threshold 1 %); [I] these are functions the two
  PRs change (the diagnostics do not name them). build.py prints its standing "retrain before each release" warning because the source is not the profile's
  pin; for the pin batch that takes this branch the profile is retrained anyway (D338).
- Narrowing gate (release): 797 unique sites, baseline 808, 0 new.
- Layouts on C: (copies of 0960's `F:/c5-64bit-work/0960/r2/srv-pgo/bin`, server.exe `ee255619`, the one 5277's D24 ran
  with): `C:/c5-64bit-work/5286/layout-pin/bin` with 5277's pin release-pgo DLL `B040F6B4` (`F:/c5-64bit-work/5277/pgo/rel`),
  `layout-take/bin` with `ebfc6a81`. `layouts-sha256.txt`, `x86-sha256.txt`, `build-x64.log`, `build-x86.log` in
  `C:/c5-64bit-work/5286`.

### 13.7 The embarked-sight probes on the new pin [L, 2026-12-07 08:12 EST, headless, workstation, plain GAP #34852, `gap3.sh`]

13.4's two probes again, because the pin moved, now with release-pgo DLLs in both arms (same server.exe `ee255619`, same
spec, seeds and turns):

| Run | DLL | 5119: A, B, CA, CB, CJ (each read) | #13801: D | CD | Case errors |
|---|---|---|---|---|---|
| pin `b2690b0e1` | 5277's release-pgo `B040F6B4...` | 0, 0, 0, 0, 0 (reads 1-3) | **5** (`7,3 8,3 9,3 7,4 6,5`, as on `bc9f5dde3`) | 2 | 0 |
| take `d039a0025` | release-pgo `ebfc6a81...` (13.6) | 0, 0, 0, 0, 0 (reads 1-3) | **0** | 2 (the same three plots) | 0 |

13.4's result holds on the new pin: #13740's leak stays fixed with #13801, and #13801's reveal case is gone on the take.
Files: `probe5119-pin-b2690.txt`, `probe5286-pin-b2690.txt`, `probe5119-take-b2690.txt`, `probe5286-take-b2690.txt`
(copied into `server/evidence/5286/`), `gap3-first.log`.

### 13.8 Game identity (D24) of the take [L, 2026-12-07 08:13-08:22 EST, workstation, plain GAP #34852, `d24.sh`, `gap3.sh`]

`run_d10.py --games tiny,standard --allow-subset --jobs 4`, x86 = the i0 take's release DLL `a3614827` (13.6), x64 =
`layout-take/bin` (release-pgo `ebfc6a81`, server.exe `ee255619`), `C5_RELEASE=Release-5.5`: **PASS**, tiny pass / pass /
pass (193 s), standard pass / pass / pass (454 s), wall 455 s (`d24-report.txt`). The first attempt (08:12:57) ran without
`C5_RELEASE` and failed in 15 s with every game stopped in the cache phase on the 5.4.8 database (`gap3-first.log`; runbook
trap line added; not a DLL fault).

Against the pins' own D24 games (`d24.sh cmp`, `tools/d10/statscmp.py` per game and arm, `d24-cmp.log`): the reference is
0960's run of 2026-12-05 (`F:/c5-64bit-work/0960/r2/d24-v1`: x64 release-pgo `34333393` of `bc9f5dde3`, x86 `24bd72df` of
`536ab00f1`); 5277's own D24 of `b2690b0e1` ran on the laptop and its statistics are not on the workstation, and 5277
showed `b2690b0e1` IDENTICAL to `bc9f5dde3` in its identity games (its ticket log, 2026-12-06 18:17).

| game | arm | rows compared | result |
|---|---|---|---|
| tiny (0 -> 100) | x64 direct | 32901 in 16 tables | IDENTICAL |
| tiny | x86 direct | 32901 | IDENTICAL |
| standard (0 -> 200) | x64 direct | 364228 | IDENTICAL |
| standard | x86 direct | 364228 | IDENTICAL |

So no unexpected difference: in these four games neither #13798 (a first ideology through an AI vassal or team-follower
exit, or a human choice, by a player with a `PolicyGEorGM` trait; or a Lua listener of `PlayerAdoptPolicyBranch` that
changes state) nor #13801 (a water-land `setXY` whose sight or civilian withdrawal outcome differs) changed any logged game
result [L]; whether those paths were reached at all is not logged [I: tiny and standard AI games of 100 and 200 turns
rarely reach ideologies by vassalage; normal embark moves go through the same `setXY`, so #13801's reordering is reached
but leaves the same counts, as 13.4 and 13.7 show for visibility]. #13799 (i0 only) changes only the crash handler's scan.

### 13.9 Credits, state and what is not verified

- Credits line for the notes: CIVITAS-John (#13798, #13799, #13801). #13804 (schnetziomi5) is on both pins already as the
  project's `4df58e43b`; #13800 waits for a pin that takes #13791 (with #13817, section 16).
- For the next pin batch (after 5277; not a hotfix): x64 `take/upstream-13798-13801-x64-b2690b0e1` `d039a0025`, i0
  `take/upstream-13798-13801-i0` `dbd86bffe`. The batch retrains the PGO profile (D338) and runs its own rule A.
- Not verified: a live game with the take (only headless); a case that reaches #13798's new trait reward and hook in a game
  (no probe was written: the change was checked by reading, 13.1, and by D24's identity); #13799 on a real 32-bit crash
  (no crash was provoked); the 32-bit closed database library's handling of an implicit parent key (13.1, #13800); the
  huge game of D24 (subset run, as 0960's and 5277's).

## 14. JohnsterID's #13807 and #13808 and msw1age's speed-ups #13518 and #13519 (ticket 5294)

Ticket 5294 (p6, account A, impl-5294a), 2026-12-07, D358/D359 (trusted authors; flagged by the fork watcher 05:44).
Branch `task-5294-upstream-13807-13518`; evidence `server/evidence/5294/` (scripts and their `.log` files). For the next
pin batch, not a hotfix. Nothing was sent upstream (D344). All four were OPEN upstream (VoxPopuliTeam/Vox-Populi) when
taken, fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5294/fork` as `up/pr<n>` (`fetch.sh`,
`fetch.log`, 2026-12-07 07:2x EST; upstream master then `525c91ea3`). None was on either pin by patch id (`fetch.log`).
(Section 13, ticket 5286, takes CIVITAS-John's #13798-#13801 onto the same pin line on its own branches; the two
tickets change no file in common.)

| PR | head | commits (author, author date) | base | files | what it changes |
|---|---|---|---|---|---|
| #13807 | `b03b5f7fb8f1d67d759365be3b565d740fc700cd` | `7ae043d61` "Rebuild the tactical zones only on the game core thread", `7fe6b9a0b` "Give the UI its own longest trade routes", `b03b5f7fb` "Store the unit upkeep only on the game core thread" (JohnsterID, 2026-12-07 11:02, 11:17, 14:20 +1100) | master `525c91ea3` | CvTacticalAnalysisMap.cpp, CvTradeClasses.cpp/.h, CvTreasury.cpp (+19 -7) | three values UI calls wrote and the AI then used are written only on the game core thread |
| #13808 | `34fa1c3a30801e864ba4fd0d46dd2fb4a0f30098` | one: "Pick the same artifact on every machine" (JohnsterID, 2026-12-07 13:26 +1100) | master `525c91ea3` | CvCity.cpp, CvCultureClasses.cpp/.h (+14 -6) | a dig's artifact is picked from the map seed, the plot and an extra seed instead of SQLite `Random()` |
| #13518 | `f5f6c24f82e1f3b92100fb64373822c8d78f4397` | one: "Memoize the build route callbacks per route search" (msw1age, 2026-10-30 13:57 -0400) | master `ac3b46ec2` | CvAStar.cpp/.h, CvCityConnections.cpp (+166 -18) | a per-search memo of `BuildRouteCost` and of `BuildRouteValid`'s plot terms |
| #13519 | `ed15865723b38c1ef7ef464085b36c1b7070e4bf` | one: "Build the tactical dominance zones and their strengths with less work" (msw1age, 2026-10-30 14:23 -0400) | master `ac3b46ec2` | CvTacticalAnalysisMap.cpp (+218 -55) | `CalculateMilitaryStrengths`, `CreateDominanceZones`, `EstablishZoneNeighborhood` with less work, same results |

JohnsterID re-tested #13518 and #13519 on master `525c91ea3` (huge map, 21 AI, 41 city-states) as equivalent and #13519
as "measurably faster" (the fork watcher's report, D358): their numbers and the authors' are theirs, not measured here,
and no speed-up is claimed by this ticket (acceptance (4); `docs/briefs/PERFORMANCE.md`).

### 14.1 The four, read line by line [C: `git show up/pr<n>`; both pins' sources, 2026-12-07]

- **#13807, commit 1 (zones).** `CvTacticalAnalysisMap::RefreshIfOutdated` returns early also when
  `!gDLL->IsGameCoreThread()`: off the core thread the last zones are read and nothing is rebuilt. Path from the UI on
  the pins [C]: `City:GetPressurePerTurn` (the religion tooltip) -> `CvCityReligions::GetPressurePerTurn` ->
  `CvGameReligions::IsCityConnectedToCity` (`CvReligionClasses.cpp` 4699, 550) -> `CvGameTrade::HavePotentialTradePath`
  (`CvTradeClasses.cpp` 258) -> `UpdateTradePathCache` -> `AddTradePathToCache` -> `IsInEnemyDominatedZone` (199) ->
  `GetZoneByPlot` -> `RefreshIfOutdated`. The UI has its own trade-path cache (`m_lastTradePathUpdateUi`, kept by 5320's
  trade package too, `../08-performance/speedup-trade.md`), but not its own zones: a UI read after an `Invalidate()`
  rebuilt the player's zones from the state of that moment, and the AI then used them.
- **#13807, commit 2 (longest route).** `CvGameTrade::Get/SetLongestPotentialTradeRoute` use `m_aiLongestPotentialTradeRoute`
  on the core thread and a new `m_aiLongestPotentialTradeRouteUi` elsewhere. The setter `insert`s, so the first value
  written for a city and domain is kept for the session (not saved); before, the UI's `UpdateTradePathCache` ->
  `UpdateFurthestPossibleTradeRoute` (`CvTradeClasses.cpp` 558-559, and 5311 in 5320's TR7 fast path, which calls the same
  setter) could write it first, and `GetTradeConnectionDistanceValueModifierTimes100` (3453: a route's distance penalty)
  read it on the core thread. On x64 the setter is reached from TR7's fast path and the original alike, so the package
  needs no change.
- **#13807, commit 3 (unit upkeep): not taken.** It stores `m_iExpensePerTurnUnitMaintenance` in
  `CalculateTotalCosts` only on the core thread. Both pins already carry the project's own fix of the same dependence,
  `5b2131eff` (bug 0116, 2026-11-13): `GetExpensePerTurnUnitMaintenance` computes `CalculateUnitCost()` on each read and
  the saved member is set once per turn in `DoGold`, so `CalculateTotalCosts` stores nothing. The commit conflicts on
  both pins for that reason (`pick-dry.log`); nothing of it is missing. When upstream merges #13807 a later pin change
  keeps the project's form (it is a superset: no reader depends on a stored value at all).
- **#13808.** `CultureHelpers::GetArtifact(CvPlot*, int iExtraSeed = 0)`: the query lists every candidate `order by gw.ID`
  (was `order by Random() limit 1`) and picks `vCandidates[seed % size]` with `CvSeeder::fromRaw(mapRandomSeed()).mix(
  plot->GetPseudoRandomSeed()).mix(iExtraSeed)`; `CvCity::processBuilding` passes the free-artifact number `iI`, so a
  building with several free artifacts can still get different ones. Callers on the pins [C]: the dig
  (`CvPlayerCulture::DoArchaeologyChoice`, `CvCultureClasses.cpp` 2866), a building with free artifacts (`CvCity.cpp`
  13904), the dig-site placement (`CvGame.cpp` 13429: only for plots whose record is a writing, which returns `m_eWork`
  before the query, so it never reaches the random pick) and Lua `Game.GetArtifactName` (`CvLuaGame.cpp` 3571, the dig
  window). SQLite seeds `random()` from the operating system, so on the pins each call can give another artifact, the
  window can name another one than the player gets, and two machines differ. This was found before in the civ5-headless
  project (`../sources/civ5-headless/history/host-ledger.md`: "no run reproduced past the first dig", fixed there in
  `6d42ad0c5`, never on the VP64 pins). With #13808 a dig's artifact changes from a random one to a fixed one: the only
  game-result difference the take may show, and only in a game that completes a dig or builds a building with free
  artifacts (`GetNumFreeArtifacts() > 0`).
- **#13518, against its text.** (a) `CvRouteSearchMemo` keeps per plot index: the cost, the plot terms of the validity
  (0 invalid, 1 valid, 2 valid exactly if the parent is safe) and `IsPlotSafeForRoute(plot, true)`, each with the stamp
  of the search that computed it; 18 bytes per plot as the text says (three `unsigned int` stamps, an `int`, two bytes).
  (b) `CvRouteSearchMemoScope` in `FindPathWithCurrentConfiguration` gives a `PT_BUILD_ROUTE` or `PT_BUILD_ROUTE_MIXED`
  search a new stamp at its start; at its end the stamp goes back to 0, or, if another search was open (a nested route
  search), to a NEW stamp, so the resumed outer search recomputes instead of reading the inner one's entries (the inner
  search's user data differ). (c) `InvalidateRouteSearchMemo` in `CvCityConnections::Update` gives an open search a new
  stamp; `Update` is reachable from inside a `PT_BUILD_ROUTE_MIXED` search through `CityConnectionGetExtraChildren` ->
  `GetDirectConnectionsFromCity` (lazy when dirty; `CvAStar.cpp` 2237 on the x64 pin). (d) Every memo write is kept only
  if the stamp did not change while the value was computed ("keep the value only if the memo was not invalidated while
  computing it"). (e) `BuildRouteValid`'s split keeps the original order: `parent == NULL || ePlayer == NO_PLAYER` first
  (not memoized), then the plot's own tests in the original order, and the parent's `IsPlotSafeForRoute` only when the
  plot term is 2, which is exactly where the original read it (`!bIsManual && !safe(new plot)`). (f) Stamp wrap at 2^32
  clears all stamps. Order-dependent behaviour: none found. The callbacks are still called once per edge in the same
  order and the A* tie order is untouched; only the work inside a call is skipped when an entry with the current stamp
  exists. Inputs of `BuildRouteCost` within one search [C, x64 pin 2821-2911]: the plot's city, route, build progress,
  pillage state, `IsRoutePlanned` (the builder AI's plans, changed between searches in `UpdateRoutePlots`, not inside
  one), `GetSameRouteBenefitFromTrait`, `IsPlotSafeForRoute`, `IsAdjacentOwnedByTeamOtherThan` and the village bonus;
  none is written by a route search or its callbacks except through `CvCityConnections::Update`, which (c) covers.
  Threads [C]: `gRouteSearchMemo` is one static. Every route search runs on the core thread: `CvBuilderTaskingAI`'s
  route planning (`Update` from `CvHomelandAI`, `CvBuilderTaskingAI.cpp` 871-1114), `IsTestCityStrategy_PocketCity`
  (`CvCityStrategyAI.cpp` 2752) and the route-to mission (`CvUnit.cpp` 31040); no Lua binding starts one. A UI call can
  reach `CvCityConnections::Update` (Lua `Player:IsPlotConnectedToPlot` runs a city-connection search on the same step
  finder) and so write the stamp, which can only make the core search recompute; it never writes an entry. The step
  finder itself (`GC.GetStepFinder()`, one object for both threads, `CvGlobals.cpp` 3697) has the same exposure on the
  pins already, and its searches take the game-core lock for that reason ("make sure we don't call this from dll and lua
  at the same time", `CvPathFinder::GetPlotsInReach`, `CvAStar.cpp` 3506), so #13518 adds none. No Lua hook is raised inside a route search's callbacks [I: none of the functions
  above raises one; not traced]. The `#if`-free code compiles the same on x86 and x64 (no pointer-size arithmetic beyond
  `size_t` indices).
- **#13519.** Read against its text [C]: (1) `CalculateMilitaryStrengths` walks the units once and visits only candidate
  zones (zone cities within `iMaxDistance`, by map row when the map does not wrap in y and either does not wrap in x or
  `floor(W/2) > iMaxDistance`, else all zone cities; plus every zone carrying the unit's plot's zone ID, found in a sorted
  (ID, index) list); each (unit, zone) pair is visited once (a per-zone last-visitor serial) and runs the original's
  zone-type test, distance test, modifiers and `Add*` calls; `GetMaxAttackStrength`, `GetMaxRangedCombatStrength`,
  `isEmbarked`, the range bonus and the citadel test are taken once per unit at its first accepted zone. Every field
  written is an `int` sum (`AddEnemy*`, `AddFriendly*`, `AddNeutral*`, the unit counts: x64 pin and i0 branch, read
  through the function's end), so the unit-major order gives the same bits. (2) `CreateDominanceZones`' ordered
  `std::set<CvPlot*, PrSortByPlotIndex>` becomes a flag per plot index with a count and a moving lowest index: the flood
  takes plots in the same order. (3) `EstablishZoneNeighborhood` resolves each plot's zone once. **On the x64 pin all
  three functions are bypassed:** 5323's P4 package (`VP64_SPEED_P4`, on in every x64 product build since 5277 by the
  marker define) calls `VP64P4::Strengths`/`CreateZones`/`Neighborhood` at the top of each and returns, so #13519's code
  runs on x64 only in a `VP64_SPEED_P4_VERIFY` build (as P4's reference) and in a marker-off build. On the i0 line (no P4)
  #13519 is live.

### 14.2 The EXE/server split: which of #13807's reads VP64 issues, and whether VP64 had the dependence [C unless marked]

In VP64 the UI's Lua runs in the EXE and its DLL calls cross the proxy on the `ui` channel; the server serves them on that
channel's own service thread and answers `IsGameCoreThread` true only inside the dispatch of `ICvGame1::Update`
(`proxy-design.md` 11.2, `server-host.md` 12, `ipc/PROTOCOL.md` 2.2). So every UI call is a non-core call to the DLL,
as on the stock EXE, and #13807's guards act in VP64 exactly as upstream intends.

| Value (#13807) | Does VP64's EXE/proxy issue the UI read? | Same order dependence in VP64 before the take? |
|---|---|---|
| Stored vassal unit upkeep (commit 3) | Yes: `Player.CalculateGoldRate` 1,113, `CalculateGoldRateTimes100` 331, `CalculateUnitCost` 2 calls on the `ui` channel in 2800's live run H-off [L, 2026-11-11, VP 5.4.8, `server/evidence/2800/live/H-off/proxy-lua-calls.tsv`] | **No**: both pins carry the 0116 fix (14.1); a UI read computes and stores nothing |
| Tactical zones rebuilt by a UI trade-path check (commit 1) | The chain is reachable from `City.GetPressurePerTurn` [C, 14.1]; no captured VP64 run lists that function [I: the banner's religion tooltip is upstream's description] | **Yes** [C]: the pins rebuild on any thread; the server's `ui` service thread is not the core role |
| A city's longest potential trade route (commit 2) | Yes: `Player.GetTradeConnectionDistanceValueModifierTimes100` 10 calls (reads it) and `GetTradeRoutes` 11 on the `ui` channel in the same run [L]; the UI's trade-path cache refresh writes it [C] | **Yes** [C]: one shared map before the take; whichever thread wrote first kept its value |

Headless games (D24, smokes) make no UI calls. The x64 server answers false also outside `Update` (a load, a new game);
the 32-bit headless host answers true always (`upstream-13522-address-space.md` 6.11.4). A zone rebuild or a longest-route
write outside `Update` would therefore go to the core caches on x86 and not on x64 with the take; 14.7's D24 part 2 (x86
direct = x64 direct) is the check that no such call changes a headless game.

### 14.3 The fork branches [C, `pick.sh`, `pick.log`, `pick-dry.log`, `fix_lines.py`, `fix_lines.log`, `linecheck.sh`, `linecheck.log`]

Picked in memory (5214's method, 11.2; `pick.sh` takes each PR's commits oldest first): author, author date and message
kept, committer the handle (`C:/c5-64bit-work/keep/fork-author.txt`, D329), no cherry-pick line, PR order #13807, #13808,
#13518, #13519; #13807's `b03b5f7fb` skipped on both lines (14.1). Patch ids equal upstream's for `7ae043d61`
(`987e19f5a699`), `7fe6b9a0b` (`44396da0fe44`), #13808 (`016b2b9c5a1b`) and #13519 (`79c897924520`); **#13518's differs**
(`a023cd94dc63` against `038b9bb7e320`) in one context line only (`git range-diff`): the pins carry the A10 generation
wrap (`a10-pathfinder-generation-wrap.md`) on the line after #13518's scope line in `FindPathWithCurrentConfiguration`.
No conflict on either line apart from the skipped commit (acceptance (2)). For the MC's pin batch: each branch merges
cleanly (`git merge-tree`, 2026-12-07 09:3x) with 5286's branch of the same line (`take/upstream-13798-13801-x64-b2690b0e1`,
`take/upstream-13798-13801-i0`, section 13).

| fork branch | head | base | commits |
|---|---|---|---|
| `take/upstream-13807-13808-13518-13519-x64` | `fa2c42aa109c42d104a553152904b3fecd207df9` (Release-5.5-89-gfa2c42aa10) | x64 pin `b2690b0e1` (5277) | `29096635a` (#13807 zones), `18267cba6` (#13807 longest route), `5b028a532` (#13808), `77260d69b` (#13518), `bd21d15cd` (#13519), `fa2c42aa1` (#line renumbering) |
| `take/upstream-13807-13808-13518-13519-i0` | `cb0831d9f63903335f6de0d44ecc9ecf081afc67` (Release-5.5-61-gcb0831d9f6) | i0 pin `536ab00f1` | `a09e92097`, `f38de4f1d`, `7a95796c5`, `b0c852f0a`, `cb0831d9f` (same order) |

**The `#line` commit (x64 only).** The x64 pin's speed packages (SMALLHEAP, TRADE, P4) put `#line N` after their blocks,
naming line N of the file without them (0960's rule, runbook). #13807, #13518 and #13519 add lines above such blocks in
`CvAStar.cpp` (12 directives), `CvTacticalAnalysisMap.cpp` (5) and `CvTradeClasses.cpp` (6). `fix_lines.py` maps each
pin value through the picks' own diff of the no-package tree (`76ffde2e3`, the last x64 commit before the `#line`
packages, plus the same picks in memory) and writes the new number; one commit, author and committer the handle, numbers
only (23 lines). `server/evidence/0960/linecheck.py` against that tree: **31 directives, 0 BAD** on the five touched
files (before the fix 21 BAD; on the pin itself 0 BAD in these files; the one BAD in `VP64SpeedVerify.h` is the kit's
own nested `#line` and the same on the pin). Without the fix only `__LINE__` (assert and log lines) would be wrong; no
game result depends on it.

### 14.4 #13518 and epic 0562's P5/P6, and the other open 0562 branches [C, `p5p6.sh`, `p5p6.log`, 2026-12-07]

Neither P5 (`perf/speed-p5-55` `d627ef1f6`, ticket 5322) nor P6 (`perf/speed-p6` `8c7dbbf06`, ticket 5325) is on a pin;
this take is on the pin line first, so they rebase over it. Each package's own commits replayed in memory onto the pin
and onto the take: P5 and P5+P6 apply cleanly onto the pin `b2690b0e1`; onto the take P5's first commit `419e47026`
conflicts in **one hunk only**, the `#line 4518` at the end of `CvAStar.cpp` (the take renumbered it to `#line 4663`;
P5 adds its PF9/PF14 block after it and ends it with its own `#line 4518`). Resolution for lead-0562: keep P5's block and
write `#line 4663` in both places (then the 0960 line check). P3 (`perf/speed-p3-55`) and P7 (`perf/speed-p7-55`) replay
cleanly onto the take. Behaviour: P5's PF9 (`VP64P5BuildRouteCost`) keeps `BuildRouteCost` per plot per finder
generation, the same memo #13518 makes; with both, PF9 caches an already memoized value (exact, redundant). PF9 is also
safe in #13518's invalidation case: `CvCityConnections::Update` runs `GetPlotsInReach` on the same step finder
(`CvCityConnections.cpp` UpdateRouteInfo), which bumps the generation id PF9 keys on. P5's PF12 (repeated extra children
in route and city-connection searches) skips some callback calls #13518 would answer from its memo; both exact. Whether
PF9 is still worth keeping over #13518 is lead-0562's call (a measured question, not taken here).

Both branches pushed to the fork by URL as new names, 2026-12-07 08:18 EST, on the MC's word #34828 (`push.sh`,
`push.log`: `git ls-remote` shows the two heads above, `master` unchanged at `dfacd7723`); each PR head checked
unchanged just before (`git ls-remote` of `refs/pull/<n>/head`, 08:17).

### 14.5 Compile checks without LTO [L, 2026-12-07 08:13-08:15 EST, workstation, plain GAP #34854-#34857, `gap.sh`, `compile.sh`]

- x64 `fa2c42aa1`, `build.py --unlocked --config fast --shorten --stubs <copy of 0960's r2 deps-pgo/stubs>` (the pin's
  marker defines on, as shipped): exit 0, 91 s; narrowing gate 797 unique sites, baseline 808, **0 new**; 0 unresolved;
  repeatability OK; DLL 16,326,144 B, SHA-256 `cc51579fddcdbb7100ebea6d1d5206d2d61eaa7c2d4bf5d8970fa235002adad0`.
- i0 `cb0831d9f`, `server/evidence/0902/build_x86.sh <tree> debug`: exit 0, cpps 29 s, link 1.3 s; DLL 22,188,544 B,
  SHA-256 `78bff700fe4a01f2c1d259230aa932b43ca079add850435b8495177d1c2cd4f5`.

### 14.6 The #13808 probe: failing first on the pin, fixed on the take [L, headless, 2026-12-07 08:15-08:17 EST]

`probe_5294.lua` through `probe.sh` (`run_server.py --lua-probe`, Continents Standard fixed seed, Release-5.5 test
database, 1 turn, 8 s a run) sets an archaeological record on six land plots and asks `Game.GetArtifactName` (which calls
`GetArtifact`, as the dig window does) 12 times per plot. **First form (ancient-ruin records): inconclusive**, one name
per plot on the pin too (`probe-lines-form1.txt`). The reason is the database [C, `artifact_candidates.py`,
`artifact_candidates.log`]: VP 5.5 has exactly ONE great work per era for the ancient-ruin, barbarian-camp,
ranged-battle and razed-city classes, so the random pick has one candidate there; only `ARTIFACT_BATTLE_MELEE` (2 per
era) and `ARTIFACT_SARCOPHAGUS` (17, no era; the class `CvCity::processBuilding` uses for a building's free artifacts
under a wonder-production trait) have more. **Second form** (sarcophagus and melee records alternating; `probes.sh`,
`probe-lines.txt`):

| Arm | DLL | sarcophagus plots (distinct great works in 12 calls) | melee plots | same on a second run |
|---|---|---|---|---|
| pin | 0960's release-pgo `34333393...` (x64 `bc9f5dde3`, the same `GetArtifact` as `b2690b0e1`) | **10, 9, 10** | **2, 2, 2** | n/a (random) |
| take | the x64 take's fast DLL `cc51579f...` (14.5) in a copy of the same layout | 1, 1, 1 | 1, 1, 1 | **yes** (`take2`: the same six names) |

So on the pins a melee battle site or a sarcophagus record gives a random artifact on each call: the dig window's name
and the received work can differ, and two machines differ. With #13808 the pick is fixed by seed and plot. In play this
matters for melee battle sites and for free artifacts under a wonder-production trait; the other classes had one
candidate already. #13807 has no headless probe: headless games make no UI-thread call, and a Lua probe cannot take the
UI role, so it rests on the reading (14.1, 14.2) [C], not run.

### 14.7 Release builds and the D24 identity check

**Builds** [L, 2026-12-07 09:05-09:14 EST, workstation, alone on the MC's GO (desk order #34861 (a); LTO START/END
#34890/#34896), `build.sh`]:

- x64 release-pgo of `fa2c42aa1` with deps/dll.lock's locked profile `vp64-b2690b0e1` (sha256 `163e9654...`):
  lld-link rc 0 in 272 s (peak private 11.0 GB), 0 unresolved, narrowing 797 / 0 new, repeatability OK, PGO **17 of
  47,492 functions unmatched** (0.036 %, under the 1 % rule; hash mismatch 7, missing 10: the functions the picks change;
  the retrain warning only because the profile is the pin's); DLL **`73212c871def6e17cc7a1225230d9b81a6a3a74c7a74f1fa629858558c208f12`**
  (19,433,472 B), out `C:/c5-64bit-work/5294/dll-pgo`, in `layout-take/bin` (a copy of 0960's `r2/srv-pgo/bin`, server.exe
  `ee255619...`). The release take retrains the profile on the batch's head (D338), as every pin change does.
- x86 release of `cb0831d9f` in the link place: cpps 37 s, link 177 s; DLL
  **`8bc735280a0b4258b03dd26789c07d0566954eb0ea0bf14cb2d6e95ab314cf67`**, in `C:/c5-64bit-work/5294/x86-take`.

**D24** [L, 2026-12-07 09:16-09:24 EST, workstation, plain GAP #34897-#34904, `d24.sh`, `d24-report.txt`,
`d24-cmp.log`]: `tools/d10/run_d10.py --games tiny,standard --allow-subset --jobs 4` with `C5_RELEASE=Release-5.5`,
x86 = the i0 take's release `8bc73528...`, x64 = `layout-take/bin` with the release-pgo `73212c87...`: **PASS**, tiny and
standard pass/pass/pass (writer identity, x86 direct = x64 direct: tiny 32,901 rows, standard 364,228 rows in 16 tables,
cross-load), 479 s. Then `tools/d10/statscmp.py` of each direct game and arm against 0960's D24 run of the pins
(`F:/c5-64bit-work/0960/r2/d24-v1`, 2026-12-05: x86 `536ab00f1`, x64 `bc9f5dde3`): **tiny x64, tiny x86, standard x64,
standard x86: IDENTICAL**, every row. So in these two games (tiny 0-100, standard 0-200) the take changes no result on
either line [L]: the speed-ups #13518 (both lines) and #13519 (i0; bypassed by P4 on x64) are IDENTICAL as required,
#13807's thread rule changes nothing headless (no UI calls; the x86 host's "always core" and the x64 server's "only in
`Update`" give the same rows, so no zone rebuild or longest-route write outside `Update` matters here), and #13808 moved
no row (no multi-candidate artifact was picked in these games). The x64 comparison also spans 5277's TRADE and P4 packages
(between `bc9f5dde3` and `b2690b0e1`), identical as 5277 found. No bisection was needed. A first run at 09:15 stopped in
13 s at the database phase on both arms because `d24.sh` (5286's template) did not set `C5_RELEASE=Release-5.5`, so
run_d10 took the descriptor's current release's database and a VP 5.5 table was missing (`CvAssert.log`: the
`UnitPromotions_TerrainHeal` query); 0960's `d24.sh` sets it.

### 14.8 Credits and upstream tracking

For the patch notes of the release that carries the next pin batch (the "Thanks" line, D346): JohnsterID (#13807,
#13808), msw1age (#13518, #13519). Fixes-list text: "AI zones and trade-route distances no longer depend on what the
interface looked at (upstream #13807, JohnsterID)." and "A dig's artifact is the same on every machine and the same as
the dig window names (upstream #13808, JohnsterID)." The two speed-ups get no player-facing line (no speed-up is claimed
here). All four are named as open pull requests until upstream merges them; if one merges in another form, master's form
replaces the pick at the next pin change, and #13807's third commit stays replaced by the project's 0116 form.

### 14.9 Not verified

- #13807 in a live game: no run on the product path (EXE + proxy + server); that the zone and longest-route reads cross
  on the `ui` channel and are non-core there rests on the proxy design and the 2800 call counts (14.2) [C/L], and that
  the religion tooltip reaches the zone rebuild in VP64's UI is [I] (no captured run lists `City.GetPressurePerTurn`).
  No case of a UI-built zone changing an AI choice was reproduced.
- #13808 in play: the probe calls `GetArtifact` through Lua (14.6); a real dig (`DoArchaeologyChoice`) and a building's
  free artifacts were not run. Whether an AI or human dig in a longer game picks another work than on the pin is
  expected (melee and sarcophagus records) but not observed: the D24 games picked none.
- #13518 and #13519: equivalence rests on the reading (14.1) and on D24's two games (14.7); huge maps, the G/L/S
  identity windows of the speed packages and a war-heavy window were not run. No timing was measured (acceptance (4)).
- #13519 on x64 is live only in a `VP64_SPEED_P4_VERIFY` build (as P4's reference); that build was not made.
- The 32-bit DLL ran only in D24 (x86 direct, continuations); no x86 probe.

## 15. #13804 re-checked on the current pins: already in, nothing to take (ticket 5345, 2026-12-07)

Ticket 5345 (p6, account B, impl-5345), D387 (schnetziomi5 joined the trusted list; a fix from the list is taken once
confirmed beneficial). Branch `task-5345-upstream-13804-pantheon-holy-city`. Evidence `server/evidence/5345/`
(`check13804.sh` / `.log`, `reach13804.sh` / `.log`; own `--shared` clone `C:/c5-64bit-work/5345/fork`, fork identity
set, nothing committed or pushed in it). Nothing was sent upstream (D344). Section 13's #13804 bullet (5286) was
checked on the x64 pin `bc9f5dde3`; 5277 has since moved the x64 pin to `b2690b0e1`, hence this re-check.

**Result: #13804 is already on both current pins and on every pending take and package branch; no pick, no fork
branch, no build** [C, 2026-12-07 13:34-13:36 EST, `check13804.log`, `reach13804.log`]:

- #13804's head is unchanged, `02551f4aba52a9de382d75873a19140ad26cf51c` (author Daniel, 2026-12-07 02:12:47 +0100,
  "Initialise the holy city coordinates of pantheons", `CvReligionClasses.cpp` +2: `, m_iHolyCityX(-1)` and
  `, m_iHolyCityY(-1)` in the initialiser list of `CvReligion(ReligionTypes, PlayerTypes, CvCity*, bool)`). Its parent
  is upstream master `525c91ea3` (master's head at the check); master does not contain it (still open).
- Pins from `deps/dll.lock` / `deps/i0.lock` at main `0977c7880`: x64 `b2690b0e1`, i0 `536ab00f1`. Both have the two
  lines at `CvReligionClasses.cpp` 202-203, added on the pin line by the project's own `4df58e43b` (bug 0508,
  2026-11-17; i0-vp55, also in the x64 line's history: `git log -S"m_iHolyCityX(-1)"` from Release-5.5's base
  `b0bce8c2f` finds that one commit on both).
- `git merge-tree --write-tree --merge-base=up/pr13804^ <pin> up/pr13804`: exit 0 on both, and the result tree equals the
  pin's own tree (x64 `d5bf3f6f5`, i0 `89638df2e`): a pick would be an empty commit.
- `4df58e43b` is an ancestor of every pending branch on the fork: `take/upstream-13798-13801-x64-b2690b0e1` `d039a0025`,
  `-i0` `dbd86bffe`, `take/upstream-13807-13808-13518-13519-x64` `fa2c42aa1`, `-i0` `cb0831d9f`, and 0562's
  `perf/speed-{trade,p3,p4,p5,p7}-55`.

**What the PR fixes and where VP64 reaches it** [C, the x64 pin's source, `reach13804.log`]: `FoundPantheon`
(`CvReligionClasses.cpp` 1118) builds the pantheon as `CvReligion(RELIGION_PANTHEON, ePlayer, NULL, true)`; without the
initialisers the two coordinates keep whatever the stack held, then `Serialize` (223-224) writes them into every save and
MP stream, and these read them: `CvReligion::GetHolyCity` (266), `CvGameReligions::GetHolyCityReligion` (1871: a city that
sits at the garbage coordinates reads as the pantheon's holy city), the achievement check (5736), and the `plot(...)`
look-ups in `CvBeliefClasses.cpp` 2145, `CvEconomicAI.cpp` 2274, `CvPlayer.cpp` 43877, `CvVotingClasses.cpp` 5338. The
garbage depends on code layout, so it differs between the x86 and x64 builds and between PGO builds of one source; it
was found that way (`IsReligionOwner` flipping on pantheon rows between two builds of one commit, bug 0508,
`upstream-drafts/0508-pantheon-holy-city.md`; `../08-performance/speedup-p1-pgo.md` section 6).

**Beneficial** (acceptance (3)): already established for the same two lines under bug 0508 [L, 2026-11-17, the draft's
"Fix branches and checks"]: D24 PASS with x86 = x64 on the fixed DLLs (tiny, standard, huge), today's games IDENTICAL to
the pin, and two builds of one source that logged different values now log the same. Every D24 and statscmp run since
(5286, 5294) was on DLLs that carry it. No new run was needed and none was made (no GAP requested).

**Take list for the next pin batch:** nothing to add for #13804. When upstream merges it, the next pin change merges it
onto the project's `4df58e43b` without a conflict (same lines, same place) and the project's commit becomes redundant
with master's.

**Credit** (D346 "Thanks" line): schnetziomi5 (#13804) reported and fixed the same defect upstream independently; VP64
ships the same fix since bug 0508. As VP64 takes no code from #13804, a credits line is the MC's choice; suggested text:
"schnetziomi5 (upstream #13804, the same pantheon fix VP64 already carries)". The 0508 upstream draft
(`upstream-drafts/0508-pantheon-holy-city.md`) need not be sent: #13804 is that pull request.

## 16. JohnsterID's #13817 (foreign key messages name the column): does not apply to either pin (ticket 5370, 2026-12-08)

Update 2026-12-08 08:16 EST (fork watcher): upstream merged #13817 at 13:16 UTC, merge `756a37aba`. Nothing changes here: it still goes in with #13791 and #13800 at the next pin taken from upstream master.

Update 2026-12-08 13:4x EST (lead-5381): that pin is beta 8's (D395). #13791, #13800 and #13817 (`756a37aba`) are
taken on both arm-U branches of ticket 5381: section 18.

Ticket 5370 (p3, account B, impl-5370), D358 (trusted author; flagged by the fork watcher 2026-12-08 05:44). Branch
`task-5370-upstream-13817`. Evidence `server/evidence/5370/` (`fetch.sh` / `.log`, `inspect.sh` / `.log`, `logger.sh` /
`.log`; own `--shared` clone `C:/c5-64bit-work/5370/fork`, nothing committed to a branch or pushed from it). Nothing was
sent upstream (D344).

**Result: not taken, no fork branch, no build** [C, 2026-12-08 05:4x EST]. #13817 edits code that neither pin has; it
goes with the pin change that takes upstream master's foreign key check (#13791 and #13800, both merged upstream).

- **The PR** (`fetch.log`): head `dd52602a8f4a1f68c061258769304daa5a614579`, one commit, author JohnsterID, author date
  2026-12-08 20:24:57 +1100, "Name the column in foreign key validation messages", `CvDllDatabaseUtility.cpp` +11 -7;
  OPEN (not on upstream master `de942847e`, which is its parent). It changes the DLL-side `ValidateFKConstraints` of
  #13791: the "Invalid Reference on T.C - "v" does not exist in P" line gains `(column)` (the parent's primary key when
  the reference names only the table, e.g. `Buildings(ID)`), and that line is built in a `std::string` instead of the
  1,024-character `szMessage` buffer (a longer value gave an empty Database.log line). The lines are written only when
  `ValidateGameDatabase = 1` (config.ini, off by default); the same references pass and fail.
- **Its base on upstream master** (`inspect.log`): #13791 merged as `116f36e50` (JohnsterID, 2026-12-06, "Faster foreign
  key check when the game database is validated", +120 -1) and #13800 merged as `fe63214d3` (John Chen, 2026-12-07,
  "Validate foreign keys that use an implicit parent key"; correction to section 13.1, which saw #13800 open: it was
  merged upstream on 2026-12-07). No other upstream commit touched the file between them and #13817.
- **The pins** (x64 `b2690b0e1`, i0 `536ab00f1`, from `deps/*.lock` at main `0a7d718d8`): neither carries #13791 or
  #13800 (`git cherry`: `+` for every commit of the three PRs on both pins; `mapParentCopies` 0 hits; both still call
  the database library's own `DB.ValidateFKConstraints()` at `CvDllDatabaseUtility.cpp` 550). #13817 alone onto either
  pin: `merge-tree` CONFLICT in `CvDllDatabaseUtility.cpp` (acceptance (2): applies to neither line, because its context
  is #13791's function).
- **The chain applies**: `116f36e50`, `fe63214d3`, then #13817, picked in memory in that order, are clean on both pins
  (x64 tree `dbdd09ccc`, i0 tree `d48f167e7`; dangling commits in the clone only, no branch). So a pin change that takes
  upstream master's two merged commits can take #13817 after them without a conflict. Not done here: #13791 is a
  separate change (it replaces the library's check with a DLL-side one) outside this ticket's scope; asked of the MC on
  the ticket thread (#36036), default "take nothing"; the MC agreed (#36037: no take branch).
- **Against the pending take branches** (`pending.sh`, `pending.log`; MC #36037): 5286's
  `take/upstream-13798-13801-x64-b2690b0e1` `d039a0025` and `-i0` `dbd86bffe`, and 5294's
  `take/upstream-13807-13808-13518-13519-x64` `fa2c42aa1` and `-i0` `cb0831d9f`, change nothing in
  `CvDllDatabaseUtility.cpp` against their pins and carry none of the three commits (`git cherry` `+` each); the chain
  `116f36e50` + `fe63214d3` + #13817 picks cleanly onto each of the four. So the pin batch can take these branches first
  and the chain after, or the reverse. 5286's first x64 take `take/upstream-13798-13801-x64` (`5d0bcbbce`, on the old
  pin `bc9f5dde3`) is the record only and was not checked.
- **What VP64 writes today** [C, `tools/x64-dll/cvgamedatabase/src/Connection.cpp` 623-697]: on the x64 pin the DLL's
  `DB.ValidateFKConstraints()` runs the project's own x64 database library, whose message is already a `std::string`
  (no 1,024 cut at that point) and already checks an implicit parent key against `PrimaryKeyColumn` (13.1), but names
  only the parent table, not the column. Whether the logger that receives the line cuts it was not read [I: not
  checked]. The 32-bit pin's message comes from the closed library, not read here.
- **Acceptance (3)** (release build, D24, headless start): not run, as nothing was taken; no GAP or LTO was asked for.
  A headless start would not show the message anyway unless `ValidateGameDatabase = 1` is set (off by default).
- **For the next pin change** (D44, log only, not a hotfix): take `116f36e50`, `fe63214d3`, and #13817 (its merged
  form if upstream merges it by then) together, on both lines. Credits line then: JohnsterID (#13791, #13817), CIVITAS-John
  (#13800).

## 17. #13818 (espionage duration texts): the DLL line on take branches, held until a VP release carries its XML (ticket 5372, 2026-12-08)

Ticket 5372 (p3, account B, impl-5372), D358 (flagged by the fork watcher 2026-12-08 07:4x). Branch
`task-5372-upstream-13818`. Evidence `server/evidence/5372/` (`fetch.sh` / `.log`, `prmeta.log`, `inspect.sh` / `.log`,
`missions.py`, `xmlform.sh` / `.log`, `md5check.sh` / `.log`, `pick.sh` / `.log`, `push.sh` / `.log`, `compile.sh` /
`.log`, `gapwait.sh`, `acceptance.txt`;
own `--shared` clone `C:/c5-64bit-work/5372/fork`, fork identity set). Nothing was sent upstream (D344). Route chosen by
the MC on the ticket thread (#36155 question, #36156 answer: route (a)).

**Result: the DLL line is on two pushed take branches, and it stays OUT of the pin batch until a Vox Populi release
carries the pull request's XML; the installer gets no XML rows** [C, 2026-12-08 07:3x EST].

- **The PR** (`fetch.log`, `prmeta.log`, 07:3x EST): upstream #13818 "Fix espionage duration texts", opened by Hokath
  2026-12-08 12:11 UTC, closes upstream #13795, OPEN, not a draft, head `2a0c6a847ea8d7b1e57ae1244a75d8d03e113ca9`
  (unchanged since the watcher's flag), merge base with upstream master `525c91ea3`. Two commits, both authored by
  JohnsterID (2026-12-06 09:18:31 +1100): `293ef48c3` "Show the turns in spy mission texts" (`CvCity.cpp` +1/-1,
  `(1) Community Patch/Database Changes/Events/NewEventTables.xml` +10/-2, `(2) Vox Populi/Database Changes/Text/en_US/
  Events/NewEventText.xml` +11/-11) and `2a0c6a847` "End Arson in the Dockyards after its duration" (`(2) Vox Populi/
  Database Changes/Events/NewCityEvents.xml` +1: `<Expires>true</Expires>` on `ESPIONAGE_EVENT_CHOICE_ARSON_DOCKS`).
  Neither is on upstream master, either pin or Release-5.5 (`git cherry` `+` everywhere).
- **The DLL line** [C, `inspect.log`; the x64 pin's `CvCity::GetScaledSpyEffectText`, `CvCity.cpp` 5055-5122]: the spy
  mission notification text (`SpyMissionEffect`) gets argument 5 = `TXT_KEY_EVENT_YIELD_SCALED_NOTIFICATION_TURNS`
  ("[NEWLINE]Lasts for: {1_Turns} Turns", Release-5.5 `NewNotificationText.xml` 505) only when the mission `Expires()`;
  the PR fills it for every mission with `getEventDuration() > 0`. Only that string changes: it is the notification's
  text, no game state reads it, so the D24 identity of a game cannot change through this line [C by reading; no run].
- **Which half needs which** [C: Release-5.5's 13 spy missions by `missions.py` and their `_EFFECT` texts]: the
  missions with a duration and no `Expires` are Sabotage Production, City Infiltrate, Arson Docks, City Defenses (with
  text use of `{5_Duration}`), and Steal from Treasury, Economic Tiles, Steal GW (no `{5_Duration}` in the text: the
  line changes nothing there). Release-5.5's effect texts of the first four read "... for {5_Duration} turns." or
  "... for {5_Duration}.":

  | Texts \ DLL | Pin DLL (`Expires()`) | DLL with #13818 |
  |---|---|---|
  | Release-5.5 XML | Expires missions: "for [NEWLINE]Lasts for: N Turns turns." (Hijack) or "for [NEWLINE]Lasts for: N Turns." (Poison Water, Leaflets); the four others "for  turns." (#13795) | the four others ALSO "for [NEWLINE]Lasts for: N Turns turns.": **worse** |
  | #13818 XML | every Expires mission (Arson Docks now one) ends with the "Lasts for" line; the three others show no duration, no garble | every mission with a duration ends with the line: **fixed** |

  So **the DLL line needs `NewEventText.xml`** (alone it garbles four notification texts), while **the XML may ship
  without the DLL line** (it also fixes "for 10 Turns turns" in eight `_HELP` tooltip texts, whose argument 5 already
  holds the word). `NewCityEvents.xml`'s `Expires` is not a text fix but a **game rule fix**: Arson in the Dockyards'
  -20% Production and Gold now ends after 10 turns (a city hit before keeps it in that save, by the commit's text), and
  with the old texts it would also turn Arson's notification into the garbled form, so it goes with `NewEventText.xml`.
  `NewEventTables.xml`'s change is entirely inside the XML comment of lines 47-111 (documentation of the text
  arguments): no database effect.
- **Applicability** [C, `inspect.log`]: both commits, picked in memory in order by `git merge-tree --write-tree`, are
  clean on the x64 pin `b2690b0e1`, the i0 pin `536ab00f1` and on Release-5.5 (the three XML files at Release-5.5 and on
  both pins are the PR base's blobs: `ab993e9ce`, `1f104169f`, `64771cd93`); the `CvCity.cpp` hunk applies to each pin's
  file at offset +6 (line 5095). Unlike #13817 (section 16) it needs no other upstream commit.
- **5.4.8** [C]: no rows. Its `NewEventText.xml` (`68bff1024`) has no "{5_Duration} turns" line (0 against 5.5's 8), it
  has no Arson Docks mission (City Defenses' duration is 5 there, and Urban Unrest exists), and the PR's text commit
  conflicts with its file. Its DLL has the same `Expires()` line (5104), but no VP64 DLL line is built on 5.4.8 for this.
- **The take branches** (`pick.log`, `push.log`, 2026-12-08 07:37 EST): one commit per line holding only the
  `CvCity.cpp` hunk of `293ef48c3` (patch id `4c4f8874...` equal to that hunk's), author JohnsterID with the author date
  kept, committer the public handle, the author's message plus one closing paragraph naming the upstream PR and saying the
  database files are not in the commit, no cherry-pick line (D329). Made without a checkout: the pin's tree with the one
  blob replaced (`commit-tree`). **`take/upstream-13818-x64` `485d1185e7761295be5e0e789cd9ce1a67629b79`** on
  `b2690b0e1`, **`take/upstream-13818-i0` `beda376617cfb178b8f1ca31bc5b9c470bd885c0`** on `536ab00f1`; pushed to the fork
  as new branches (ls-remote equal to the local heads).
- **Compile checks** [L, 2026-12-08 09:12-09:14 EST, workstation, plain GAP #36231-#36233 on MC GO #36161, `compile.sh
  x64 i0`, `compile.log`]: x64 `build.py --config fast --unlocked --shorten` (stubs of 0960's pin deps) exit 0, 76 s,
  0 unresolved, narrowing gate 797 sites against the baseline's 808 (0 new), DLL sha256 `8f39114c...`; i0
  `build_x86.sh debug` exit 0, DLL sha256 `a49113c2...`. Each step through `quietlock.py run`.
- **Release build and D24**: not run, by route (a): nothing goes into a pin until the XML ships with VP, and the line
  cannot move game state (above).
- **For the pin batch** (MC #36156): **do not take** `take/upstream-13818-*` into the next pin batch on its own. Take it
  with the first Vox Populi release that carries #13818's `NewEventText.xml` (upstream's merged form if it changes before
  the merge: re-read the DLL hunk then); the installer gets no XML rows for it (section 20 of
  [upstream-lua-fixes.md](upstream-lua-fixes.md): why the installer route does not reach the modpack form). Credits line
  then: JohnsterID (#13818's commits), Hokath (opened the PR).

## 18. Upstream master Release-5.5..aca3e581e for the beta 8 pin (ticket 5381 step 0, D395, 2026-12-08)

The owner's D395: beta 8's DLL takes every DLL change upstream made from tag `Release-5.5` to master `aca3e581e`
(fetched read-only 2026-12-08 13:12:56 EST) not already in the pin, holding by name what needs unshipped data (H1),
breaks D239 save compatibility (H2) or conflicts beyond a plain resolution / fails the checks (H3). Upstream has no
5.5.1 release, tag or branch. Work by impl-5381b (13:10-13:38 EST), offline, picks in memory (merge-tree +
commit-tree, no checkout), nothing pushed. **The full per-commit table: `tools/release/evidence/5381/upstream-table.md`
(and `.tsv`) on branch `w-5381b` f3d3ee1db**; scripts in `tools/release/evidence/5381/scripts-5381b/`.

- 109 commits, linear. Taken on both lines 31 (26 whole; the DLL part only of #13784, #13729, #13662, #13714; #13811
  with a plain resolution: only the `const` of our 0116 fix 5b2131eff kept). Per line 3: #13754 (i0 already in, x64
  not by design, section 5), #13799 (i0 only, follows #13754), #13680 (i0 taken; x64 held H3: its vectored handler would
  end the server before the server's own crash route and show a MessageBox from a hidden process). Already in 21 (patch
  id; equals the MC's `git cherry b2690b0e1 upstream/master Release-5.5` count). Held H1 5: #13668, #13648, #13702,
  #13818 (section 17), ef8ebb570 (reads TXT_KEY_WP_* keys only the new XML has). H2 0 [C by reading 42 hits in 7
  commits; #13793's buffered save writes pass the same bytes in the same order; #13658 loads and saves the same member in
  the same order]. H3 1: #13698 (would replace our danger-list fix bc1728e75; we lose its 64 -> 40 B entry). Cancelled 2
  (#13705 and its revert). Not DLL 46.
- 5286's take commits (#13798, #13801, #13799 on i0) are replaced by master's forms (equal patch ids); #13791, #13800,
  #13817 are taken in that order (section 16). 5294's #13807, #13808, #13518, #13519 are NOT on master at aca3e581e:
  they stay picks from 5294's take branches (section 14), on top of the arm-U branches.
- Branches (local in the clone `C:/c5-64bit-work/5381/fork-up`): x64 `x64-0.1b8-upstream` 447c99146 = b2690b0e1 + 31
  picks + one `#line` commit; i0 `i0-0.1b8-upstream` 390fe54f2 = 536ab00f1 + 33 picks.
- Epic 0562's packages on this base (impl-5381a, 2026-12-08): P3's A5 skip moved into #13674's new second loop of
  `FindUnitsForHarassing` (lead-0562: exact [C], a P3_VERIFY run required); P7's MI1 fused reverse walk vs #13710's
  `reverseTarget` fix: the naive two-line fix is NOT exact (the reverse answer is set only inside the forward call,
  skipped when `target.m_iApproachScore <= 0`); exact form in queue post #36574 (thread 0562), a P7_VERIFY run
  required. Lesson for every package re-base: upstream can edit a package's `#else` line with no textual conflict and
  leave the `#if` twin on the old logic; scan for it.
- Not verified at this writing: compile (risks #13793, #13658, #13791), D24, identity; the DLL-part takes #13729 and
  #13714 were read, not run. Results go to the ticket's verdict `tools/release/evidence/5381/verdict-step0.md`.

## 19. Upstream status of #13690, #13767 and #13734 against Release-5.5.1 and beta 8's pins (ticket 5387, 2026-12-08)

Ticket 5387 (p3, account B, impl-5387), from the Lightbearer's proposal on desk 0163. Branch
`task-5387-upstream-status`. Read only: nothing posted upstream (D344), no DLL change, no build. Evidence
`evidence/5387/` (scripts `clone.sh`, `check*.sh`; logs `check*.log`, `gh-prs.log`, `gh-13690-commit.log`). Git checks
ran in an own `--shared` clone `C:/c5-64bit-work/5387/fork` of 5381's fork clone, refs copied locally (nothing fetched
from the network): tag `Release-5.5.1`, upstream master `aca3e581e` as 5381 fetched it at 13:12 EST, beta 8's heads.
The pull request states were read with `gh pr view -R VoxPopuliTeam/Vox-Populi` and `gh api .../commits/<sha>` at
17:54 EST (public pages, read only).

**Tag and pins** [C, `check.log`]: `Release-5.5.1` = `7b6fd9864` ("5.5.1 Release", RecursiveVision, 2026-12-08 12:57:23
-0500; tag object `04dec8a01`). Its parent is upstream master `aca3e581e`: `merge-base Release-5.5.1 up/master` =
`aca3e581e`, `rev-list --count Release-5.5..Release-5.5.1` = 110 against 109 for master, and the one extra commit changes
only the shipped DLL binaries, modinfo and civ5proj files, the licence texts and `VPSetupData.iss` (`check2.log`). So
5381's master range (section 18) is exactly Release-5.5.1's DLL source. Beta 8's pins: x64 `x64-0.1b8-pins-h1`
`077dc9808`, i0 `i0-0.1b8-u2-h1` `a30fb45b7` (`deps/dll.lock`, `deps/i0.lock` per 5381).

| PR | Upstream state (read 17:54 EST) | In Release-5.5.1 | In beta 8's pins | Ticket |
| --- | --- | --- | --- | --- |
| #13767 (JohnsterID, espionage tables for AI-only majors) | MERGED 2026-12-08 07:52:59 UTC, squash `44e73decb` (PR head `e259faa4b`) | yes: `git log --grep='#13767\b' Release-5.5.1` -> `44e73decb` | yes, whole: x64 `c54ac32c6`, i0 `b69f7ae2c`, `patch-id --stable` of all three `b688e15c...` equal; `merge-base --is-ancestor` exit 0 on both pins; 5381 table row 78 | 5155 unblocked |
| #13690 (JohnsterID, saves and joins record MAX_MAJOR_CIVS) | MERGED 2026-12-08 20:26:19 UTC, squash `d3dd28603` (parent `f2cb8970f`, PR head `c3a3981ea`) | no: merged 7.5 h after the tag; `d3dd28603` and its parent are not objects in the clone, which holds the tag's whole history; `--grep='#13690\b'` empty on the tag and every local ref | no: no commit names it, no `SAVE_MAJOR_CIVS_TAG` / `m_iMaxMajorCivs` in either pin (`check5.log`) | 5143 re-blocked |
| #13734 (CIVITAS-John, tactsim stops planning moves the game refuses) | OPEN, head `fe56f380b`, last update 2026-11-30 17:56 UTC | no (`--grep='#13734\b'` empty) | no: no commit names it or tactsim in `Release-5.5..` of either pin; the head is not in the clone | 0986 re-blocked |

**#13767 and save compatibility** [C, `check3.log`, `check4.log`]: the merged form is two lines in
`CvPlayerEspionage::Init`: the early return tests `GetID() >= MAX_MAJOR_CIVS` instead of `!isPlayable()`. It changes no
serialised layout: the reader takes the three per-player tables by count (`uiNumCivs` before each, `CvEspionageClasses.cpp`
6604-6633 on `077dc9808`). With VP or CP data every major civilization is Playable, so the tables, and the saved bytes,
are the same as before. Only a mod civilization with Playable = 0 and AIPlayable = 1 now gets tables (MAX_MAJOR_CIVS
entries instead of 0), which a reader without the change also reads by count; stock 5.5.1 has the change anyway. 5155's
hold was written against the earlier head `e259faa4b`'s description ("still not save compatible for games with an
AI-only major civilization"); for VP data the D239/D240 concern does not arise, and the player's stock VP 5.5.1 carries
the same code, so a VP64 beta 8 save and a stock 5.5.1 save of one game are read by the same logic. *(Replaced
2026-12-10: "Not verified live: no save pair was run"; ticket 5155 ran it, next paragraph.)*

**#13767 in beta 8 as cut, and the save pair (ticket 5155, 2026-12-10).** Beta 8's pins moved after the table above was
written; the released ones hold the change too [C, `evidence/5155/pins.sh`, `pins.log`]: x64 `22a12e2bc` has
`c54ac32c6` and i0 `f8326e6d8` has `b69f7ae2c`, both with `44e73decb`'s patch id `b688e15c...`, and no later commit names
#13767 or #13705. The 0.1b8 installer for VP 5.5.1 (`0c155d8b...`) ships the x64 DLL `9dc38795...`, whose version string
is `Release-5.5-138-g22a12e2bca`. In `CvEspionageClasses.cpp` the x64 pin differs from the tag in 15 lines: 14 write a
table's count as `(uint)`, so the x64 build saves it in 4 bytes as the 32-bit one does, and one is a `min<size_t>`.

The pair ran on 2026-12-10, 13:01-13:21 EST, on oldpc's VP 5.5.1 copy `tb1-551` (mods form, EXE 26577625; MC-B's grant
#38731) and **passes both ways** [L, `evidence/5155/acceptance.txt`]. One 22-civ game went through three jobs, each
loading the save the one before had written. `digest.lua` read the state before each save and after each load: cities,
units, population, gold, faith, culture and techs per player, every spy's city, rank and state, and
`GetNumTechsToSteal` for all 22 major slots (the sizes of `m_aaPlayerStealableTechList`, one of #13767's three tables).

| Job | Runs | Loads | Result |
| --- | --- | --- | --- |
| `20261210-130056-b796` | the 32-bit 5.5.1 DLL, no patch file | a copy of `VP55-HUGE_0350-B` (`87fbdfec...`) | turn 350 played, saved at 351 (`7324dbdf...`) |
| `20261210-130814-934f` | beta 8's shipped files, patch on | that stock save | **29 of 29 rows equal**; the server: "the running DLL 22: loads"; turns 351-352 played, saved at 353 (`44a26368...`) |
| `20261210-131425-2150` | beta 8's files after `vp64helper off` (the code of "Remove 64bit patch"): mode=off, the 32-bit 5.5.1 DLL | beta 8's save | **29 of 29 rows equal**; turns 353-354 played, saved at 355 (`68dcc8a3...`) |

The digest does react: 9, 18 and 12 rows changed over each job's own turns, and the tables held entries (38-39 spies in
the game). Every job restored the copy by SHA-256 and `provision.py verify` returned 0. No earlier check had loaded a
beta 8 save on the 32-bit DLL (5384 loaded 0.1b7's saves on beta 8, `cut-saves.md` section 5).

Not covered: the DLL file VP ships (`68737006...`). The 32-bit side was the project's -ia build of the tag's source
(`5b131612...`), because the shipped DLL has no Lua channel to drive or read the game. Also not covered: the installer's
`pack=1` check (its manifest names the shipped DLL), a 43-civ game, the modpack form, a game started on 5.5.1 (this one
was started on 5.5), and the tables `m_aiNumTechsToStealList` and `m_aiNumSpyActionsDone` read directly (no Lua method
returns them). Trap: `product_path.py` takes the newest folder under `Logs/VP64/run`, so a run without a server reports
the previous job's server logs and LOUD count; job 3's `server.log` is job 2's, byte for byte.

**#13690 as merged** [C, the merge commit's message and file list, `gh-13690-commit.log`]: five files
(`CvDllNetInitInfo.cpp` +15/-1, `.h` +2, `CvGame.cpp` +14, `CvGameCoreUtils.h` +9, `CvGlobals.cpp` +29). Saves store
MAX_MAJOR_CIVS after the game core version in the low byte of a tagged value; a save whose count differs **or that has no
tag (every save made before the change, so every VP 5.5.1 and VP64 beta save)** is refused: the reason goes to
CustomMods.log and a message box (unless error popups are off), then the game closes. `CvDllNetInitInfo` carries the
count; a joiner with another count leaves in Commit; older hosts without the count are accepted. Its own text: "saves
made with it do not load in builds without it". So it breaks save compatibility both ways (H2 by 5381's rule) until a VP
release players install carries it, and on that release old saves stop loading on stock VP as on VP64. Consequence for
the next pin taken from upstream master past `aca3e581e`: hold `d3dd28603` (H2) unless the pin moves to a VP release
tag that contains it. 5143's acceptance (message box in the server process against D118, the 22/43 pair) stands.

**#13734** [C, `gh-prs.log`]: unchanged since 2026-11-30; 0986 keeps waiting on upstream's merge. Its repository name
is now VoxPopuliTeam/Vox-Populi (D378).

## 20. Alpakinator's Linux click fix (#13825, now part of #13828) on the h2 pins (ticket 5397, 2026-12-09/10)

Ticket 5397 (p4, account B, impl-5397), D358 (Alpakinator is on the trusted list). Branch
`task-5397-upstream-13825-r3`. Evidence `tools/release/evidence/5397/`; own `--shared` clone `C:/c5-64bit-work/5397/fork`, handle identity set (D329).

**State, 2026-12-10 13:11 EST: both compiles and the Windows check passed; the three branches are on `VoxPopuliTeam/VP64`
(branches only, no pull request), in no pin yet.** Not in beta 9's batch (MC #38707): it goes into the next pin change.
**Under Wine: NOT VERIFIED.** Wine is not available on our machines and none is installed for this (MC #38720). The effect
rests on the author's measured runs [I], and those ran his whole change, not the part taken here. It stays so until a
Linux player or the author runs a build with the take.

**The pull requests** [C, `gh api`, 2026-12-09 04:19 and 2026-12-10 12:46 EST]: #13825 (head `54d886f75`, `CvGlobals.cpp`
+161, Wine only) was closed on 2026-12-09 and folded into #13828 "Borderless fullscreen in the modpack, and fix clicks
above the cursor on Linux" (OPEN, parent upstream master `b9853a10c`). #13828 is **one commit, `221df818e`**: there are
no separate click commits to pick. Its `CvGlobals.cpp` part (+286) is one window watcher for both features.

**Why the DLL part is not taken whole** [C, by reading]: the borderless half is on when the DLL's path holds
`\assets\dlc\`, so in the modpack form it also runs **on Windows**: a thread starts, and a window whose settings say
"windowed at the monitor's resolution" loses its title bar (`SetWindowLongA` on the EXE's window). It expects the PR's
Lua to apply the resolution again. That changes stock behaviour (D255) and is ticket 5400's to judge.

**What is taken: the Wine rule only, cut out of `221df818e`.** 201 lines on i0. Eleven of them are not lines of #13828
(listed in `take28.log`): three are #13825's own, eight are comments or statements that lost their borderless half.

- `CvGlobals::init` calls `StartWindowWatch()`, which returns at once unless `ntdll.dll` exports `wine_get_version` (the
  same probe as VP64's `ring::UnderWine`). **On Windows no thread starts and no hook is set, modpack or not.**
- Under Wine a thread sets two out-of-context WinEvent hooks (window moved, window came to the front) and sleeps. 500 ms
  after an event on a window of class `WinClass_FXS` it checks once. A visible popup window without a title bar, in
  front and not on its monitor's rectangle gets one asynchronous `SetWindowPos` back onto it. After two moves that did
  not hold it stops.
- New against #13825: a window is left alone when `GraphicsSettingsDX11.ini` (DX9's file for the DX9 EXE) says windowed
  at a size other than the monitor's. Without a readable file the rule works as in #13825.
- `StopWindowWatch()` waits up to 5 s for the thread, as #13825 did. #13828's message loop there is left out: it exists
  because `SetWindowLongA` makes the thread wait for the window's thread, and the take never calls it.
- It reads and writes no game object and sends nothing over the network: no game-state, save or multiplayer effect [C].

**In the server process** [C by reading; I for the live behaviour]: the DLL runs in the x64 server, the window belongs to
the EXE. `FindWindowA`, `GetForegroundWindow`, `GetWindowLongA`, `GetWindowRect`, `GetMonitorInfoA`, desktop-wide WinEvent
hooks and an asynchronous `SetWindowPos` all work across processes on one desktop; the author ran it there. The settings
path comes from `GetUserConfigIniPath`, which `ReadCrashOptOuts` calls at the same point of `init` already. The x64 DLL
already links `user32.lib`. No product code in `shell/`, `proxy/`, `server/` or `render/` moves the window or changes its
style (only the test program `shell/standin/test_host.cpp` does, to its own). One limit [I]: `FindWindowA(class, NULL)`
takes the first such window, so with two games on one Wine desktop a server may check the other game's window.

**Headers** [C, Windows SDK 10.0.26100.0 `WinUser.h`]: the pins define `NOUSER`, which hides lines 64-12247. The functions
the change declares itself lie inside that range; the monitor and WinEvent names it uses lie after it (13608-14197), and
`HWINEVENTHOOK` is in `windef.h`. Both compiles see every name [C, below].

**The compiles** [C, `compile_5397.sh` / `compile.log`, 2026-12-10 13:06-13:09 EST, GO #38720 and #38744]:

| Take | Build | Result |
|---|---|---|
| x64 `38e77b616` | `build.py --config fast --unlocked --shorten`, 5.5 stubs | exit 0 in 145 s, 0 unresolved, narrowing 797 sites, **0 new**, 12 gone; DLL `A1CD5757...`, 13,935,616 B |
| i0 `e9d81d6c7` | `build_x86.sh` debug | exit 0 in 51 s; DLL `9FF65FEA...`, 19,924,992 B |

No x64 warning lies in the new lines. `x64-u` (arm U) was not compiled: its take is the same text as x64's. Neither DLL was
run in a game or in the headless server. The take adds 14 static imports from `user32.dll` (window, monitor, message and
WinEvent functions) [C, `llvm-readobj --coff-imports` of the x64 DLL: these and `MessageBoxA`].

**The Windows check** [C, `wincheck_5397.py` / `wincheck.log`, 2026-12-10 13:03 EST, PASS]: the window block of each
committed take, unchanged, in a console program (x64 and x86) on the workstation's Windows 11.

- After three starts and 1.5 s: threads 4 -> 4, handles 61 -> 61 (x86 81 -> 81), the settings path never looked up, the
  block's variables untouched; the stop does nothing.
- Positive control, the Wine test answered yes: threads 4 -> 5, three starts make one thread, the stop ends it. The control
  looks for a window class that does not exist and cannot move a window.
- Text: the commit changes only `CvGlobals.cpp` and adds only the block and its two calls; before the Wine test
  `StartWindowWatch` only reads its own handle and looks up `ntdll.dll`; the block names no game object.

**The branches** [C, `take28_5397.sh` / `take28.log` rc 0, 2026-12-10 12:49 EST; pushed 13:10 EST with
`push_5397.sh`, heads read back with `ls-remote`, `push.log`]:

| Branch | Head | On | Content |
|---|---|---|---|
| `take/upstream-13828-click-i0` | `e9d81d6c7` | i0 `f8326e6d8` | the take |
| `take/upstream-13828-click-x64-u` | `47769fae8` | arm U-h2 `c105cee2b` | the take `f2ea6f560` + a `#line` commit |
| `take/upstream-13828-click-x64` | `38e77b616` | x64 `22a12e2bc` | the take `c45e985f8` + a `#line` commit |

- Author Alpakinator with the date of `221df818e`, committer the handle. The message is #13825's plus a paragraph saying
  that only the Linux part of #13828 is in the commit. **The patch id cannot equal the PR's** (the ticket's acceptance
  asked for that when #13825 was a commit of its own).
- The change's context is upstream #13680, which i0 has and the x64 line holds back on purpose (section 18, H3). So
  `splice_5397.py` carries the i0 text into the x64 lines. They differ from i0 by three lines: the `uninit` call has its
  own `#ifdef WIN32` block.
- **`#line`**: the 204 new lines sit above the `VP64_SPEED_SMALLHEAP` block in `CvGlobals::getInfoTypeForString`. Its two
  `#line` numbers are in arm U as well, so **linecheck55, which takes U as the base, cannot see them** (the class of
  0960's two wrong numbers, section 6.11 of [upstream-13522-address-space.md](upstream-13522-address-space.md)).
  7970/7971 became 8174/8175, checked by `smallheap_line_check.py`: the take alone FAILS, both heads are OK. linecheck55
  over the two x64 heads: OK, 17 files.
- Trap [L, 2026-12-09]: linecheck55 `--fix` with every `VP64_SPEED_*` define "fixed" three numbers of `VP64SpeedVerify.h`
  wrongly, because `VP64_SPEED_POLICY` blocks are in arm U too. Pass the package defines only, as `check_5381.sh` does.
- **Beta 9's pin batch** (ticket 5423, head `623567bc1`, read from its local clone): the x64 take merges cleanly in
  memory. The batch does not touch `CvGlobals.cpp`, so the `#line` numbers hold (`onto_b9_5397.sh` / `onto_b9.log`).

**Replaced**: the branches of 2026-12-09 against #13825, `take/upstream-13825-i0` `6a088c0c0`, `-x64` `5a12a1c79` and
`-x64-u` `cefca134f` (`pick_5397.sh`, `line_5397.sh` and their logs). Local only, not to be used.

**At the next pin change**: pick the take commit of each line onto the new pin, then set the two SMALLHEAP `#line` numbers
again (`smallheap_line_check.py`). The take adds functions, so a PGO profile trained without it does not cover them. Compare
#13828's head with `221df818e` first (still open at that head, 2026-12-10 13:10 EST); when a pin moves to an upstream
release that has #13828, drop this take. If the take should go in before beta 9's cut, the MC wants to be asked again for a
second pin step (#38707).

## 21. #13679 (the trade path cache per thread) taken into beta 9's x64 pin (ticket 5423, 2026-12-10)

[C, 2026-12-10, `perf/evidence/0562/5423/pick13679_5423.sh`, `pick13679.log`, `check.log`] Upstream #13679
(JohnsterID, trusted list D358; merged upstream 2026-12-09 as `adb203948`, "Let each thread clear only its own copy of
the trade path cache") is in x64 `623567bc1` (branch `x64-0.1b9-pins` of VoxPopuliTeam/VP64) as `bb7f8c276`, on the
MC's word (#38618 on ticket 5423) after 5423's survey of upstream master `aca3e581e..b9853a10c`. Author, date and
message kept (`git commit -C`), committer the handle, no cherry-pick line. It applies cleanly to beta 8's pin
`22a12e2bc`; the changed lines (40) equal `adb203948`'s, while `git patch-id --stable` differs because a
`VP64_SPEED_TRADE` block sits in a hunk's context. It touches only `CvTradeClasses.cpp/.h`, where the TRADE speed
package lives: the six `#line` numbers after TRADE's blocks moved by +30 (`398c38115`, numbers only), and the
#else-drift scan of every `VP64_` block of the two files found 0 drift (its new `ClearTradePathsCacheIfRequested()`
call is at the top of `UpdateTradePathCache`, outside the package blocks). Not in the 32-bit i0 line. The same survey's
other answers: #13824 does not apply (needs #13776), #13690 stays held (section 19), #13828's Wine part is ticket
5397's, the VP 5.5.2 changes wait for a VP release pin. Details: research/08-performance/speedup-second-tier-plan.md 16.

## 22. #13833 (no use of a unit after kill(false) for lack of a valid plot) on both x64 pins (ticket 5478, 2026-12-11)

Upstream VoxPopuliTeam/Vox-Populi #13833 (JohnsterID, trusted list D358; open, head `08323b9e6`, one commit, base
upstream `b9853a10c`; a crash fix, so also for VP 5.4.8, D410). Evidence and scripts: `server/evidence/5478/`; crash
table row K74 in `research/06-tooling-and-workflows/known-crash-causes.md`.

**22.1 The bug [C, source at both pins].** `CvUnit::kill(false)` deletes the unit at once: past the `bDelay` early return
(`CvUnit.cpp` 2531 at 623567bc1) it ends in `GET_PLAYER(eUnitOwner).deleteUnit(GetID())` (2745), which calls
`m_units.Remove(iID)`, and `TContainer<T>::Remove` does `delete m_items[...]` (`TContainer.h` 174). Four callers went on
using the pointer after a failed `jumpToNearestValidPlot*`:

| Site (5.5.1 pin line) | Use after the delete | Reached when |
|---|---|---|
| `CvCity::produce`, Conquest of the World trait's free unit (`CvCity.cpp` 29952) | notification reads `getNameKey`, `getX`, `getY` | mods only (trait unused by VP) |
| `CvPlayerContracts::InitContractUnits` (`CvContractClasses.cpp` 516) | `getUnitType()`, then `setHasPromotion` WRITES into the freed unit | mods only (contracts) |
| `CvPlayer::DoSpawnGreatPerson` (`CvPlayer.cpp` 29914) | `DoGreatPersonSpawnBonus`, `incrementGreatPersonCount(getUnitInfo())`, notification | a CP policy VP turns off; the GP can normally stay in its city |
| `CvPlayer::DoCivilianReturnLogic` (`CvPlayer.cpp` 38082) | AI major: `getUnitInfo()` for the settler bonus; human: notification reads info and plot; city-state: none | a returned civilian with no valid plot near it while its owner has no city (rare) |

The four regions are text-identical at the 5.5.1 pin 623567bc1 and beta 8's 5.4.8 pin 40f92d7b6 (only line numbers
differ: 29961, 516, 29417, 37581 at 5.4.8). The PR clears the pointer (three sites) or returns (great person), and reads
the civilian's settler flag before the jump so the bonus is still counted.

**22.2 Sweep [C, heuristic + reading].** `scan_kill_after_jump.py` lists every `X->kill(false)` within 3 lines after a
`jumpToNearestValidPlot*` call in the DLL's `.cpp` files and the first later mention of `X`: 27 sites at each pin. At the
pins 15 are flagged, at the fix heads 11; each of the 11 was read: the use is in the `else` branch of the same `if`
(`CvCity.cpp` 7151, 7181, 35948; `CvPlayer.cpp` 8421, 8550; `CvMinorCivAI.cpp` 16607; `CvTraitClasses.cpp` 7917, 7932)
or a new declaration of the same name in the next loop (`CvPlayer.cpp` 45385, 45406, 45426). So after the take no
kill(false)-after-jump site uses the unit at either pin; the four the PR fixes were the only ones.

**22.3 Branches [C].** Fork VoxPopuliTeam/VP64 (new branches, nothing on master, pin branches or upstream):
`task-5478-unit-after-kill-551` `9a245a68c` on 623567bc1 and `task-5478-unit-after-kill-548` `3da68bec0` on 40f92d7b6.
`git cherry-pick` without `-x`: author JohnsterID and the author date kept, committer the handle (D329), no cherry-pick
line (D95). Both clean; `git patch-id --stable` of each equals the PR's (`34e6953b`). `#line`: CvCity.cpp has four
(SMALLHEAP) at the 5.5.1 pin, all above the hunk; the other files have none; nothing to renumber.

**22.4 ASan stand-in [L, 2026-12-11 01:2x EST, MSVC 2022 x64 `/fsanitize=address`].**
`test_unit_after_kill_5478.py` cuts each site verbatim from the fork at a commit (first line to the last use, open braces
closed) into a host with same-shape shims (kill deletes; the jump's result chosen per run). Pins: with no valid plot,
heap-use-after-free in S1 (`getNameKey`), S2 (`getUnitType`, the READ in the condition comes before the write), S3
(`DoGreatPersonSpawnBonus`), S4 AI major and S4 human (`getUnitInfo`); the S4 city-state path has no use (no report).
Fix heads: no report on any path; no notification, promotion, spawn bonus or great person count for the deleted unit;
the AI civilian return still counts 5 (settler, ancient era). With a valid plot every site behaves the same at pins and
heads. 77 steps OK (`asan-steps.txt`). This is a stand-in: the DLL itself was not run under ASan.

**22.5 Builds and push [L, 2026-12-11].** x64 `build.py --config fast --shorten` (compile and link, no LTO) of both heads,
one plain GAP: 551 head exit 0 in 116 s, narrowing gate 797 sites, baseline 809, 0 new; 548 head (`C5_VP_RELEASE=5.4.8`,
the 0.1b stubs) exit 0 in 244 s, 794 sites, 0 new; 0 errors, 0 unresolved (`build-results.txt`). Both branches pushed to
VP64 01:29 EST. Not done here: an LTO release build, a game run (no save reaches the paths), the 32-bit i0 lines (the
same code is likely there [I]). For the MC: the next 5.5.1 x64 pin change takes the -551 commit; a 5.4.8 hotfix take
(D410) the -548 commit; neither touches a VP64 package or a `#line`.

## 23. #13831 (a pact renewal checks the other trade conditions again) on both x64 pins (ticket 5495, 2026-12-11)

Upstream VoxPopuliTeam/Vox-Populi #13831 (JohnsterID, trusted list D358), merged 2026-12-11 17:19 UTC as the squash
commit `788ae0fa3ed6989e0065e6b189fabc989838b576` (one parent `25663e348`, author JohnsterID, the PR's message plus
" (#13831)"); `git patch-id --stable` equals the PR head `bf48e013f`'s (`8e8a20a9`). One file, `CvDealClasses.cpp`, three
lines removed. Low severity, no crash: D44's next pin change. Evidence and scripts: `server/evidence/5495/`.

**23.1 The bug [C, source at both pins].** Upstream 11af84d69 (axatin, 2026-03-02, "Deal renewal rework") turned a loop
over renewal deals into an `if` and kept the loop's `break;`. Inside the `switch (eItem)` that `break` leaves the case:

| Function, case (5.5.1 pin line) | What the `break` skipped |
|---|---|
| `CvDeal::IsPossibleToTradeItem`, `TRADE_ITEM_DEFENSIVE_PACT` (758) | both players' pact limit; the `bIgnoreExistingDP` adjustment (the renewed pact counted once) was dead code. A renewal was always possible, also over the limit (the limit falls when majors die or become vassals) |
| `CvDeal::GetReasonsItemUntradeable`, `TRADE_ITEM_OPEN_BORDERS` (1771) | every later reason (AI teammate, war, tech, embassy): a refused renewal showed no reason |
| `CvDeal::GetReasonsItemUntradeable`, `TRADE_ITEM_DEFENSIVE_PACT` (1855) | every later reason, the limit included |

`GetReasonsItemUntradeable` returns no text when `IsPossibleToTradeItem` says yes, so for a Defensive Pact renewal over
the limit the human saw it offered with no reason; for an Open Borders renewal that is not possible (no embassy) the
tooltip was `[ENDCOLOR]` alone. 11af84d69 is in both x64 pins (623567bc1 for VP 5.5.1, beta 8's 40f92d7b6 for VP 5.4.8),
and the three regions are text-identical at both (only line numbers differ: 758/1761/1843 at 5.4.8). The fix removes the
three `break`s. Behaviour after: a DP renewal is refused when it would take either side over its limit (the renewed pact
not counted twice), with the limit text; new deals and other items are unchanged. Game results change only where a
renewal over the limit comes up [I: the only changed branch]. Trade rules are evaluated from synced state, so MP stays
in step (the PR's LAN runs; not run here).

**23.2 Branches [C].** Fork VoxPopuliTeam/VP64 (new branches only; nothing on master, pin branches or upstream), own
`--shared` clone `C:/c5-64bit-work/5495/fork`, handle identity (D329):

| Branch | Base | Commits |
|---|---|---|
| `task-5495-pact-renewal-551` | VP 5.5.1 x64 pin 623567bc1 (`deps/dll.lock`, x64-0.1b9-pins) | pick `b63b7d58fa8d163aca4e2d630fd1b610e5b9356b` + `#line` `3e1b41ca8ede42983437a173242d43aa2c68ae14` (head) |
| `task-5495-pact-renewal-548` | beta 8's VP 5.4.8 x64 pin 40f92d7b6 (`deps/vp-5.4.8/dll.lock`, x64-548-beta8) | pick `778074b5a68f8f1b2a4d97753908c20775bfb029` (head) |

`git cherry-pick` without `-x`: author JohnsterID and the author date kept, committer the handle, no cherry-pick line
(D95); both clean, patch id of each pick = upstream's. **`#line` at 5.5.1:** `CvDealClasses.cpp` has four
VP64_SPEED_SMALLHEAP `#line` lines (two `#if defined` reserve blocks in `BlockTemporaryForPermanentTrade`, the `#if
!defined` signature of `ContainsItemTypes`), all after the first removed line, so the pick alone leaves them 1 or 3 too
high; the second commit sets 1434, 1454, 3115, 3116 to 1433, 1453, 3112, 3113 (numbers only; message "VP64 packages:
#line numbers after the upstream pick", as 5397's). `line_check_5495.py` (both block forms; 5397's
`smallheap_line_check.py` knows only `#if !defined`) gives OK at the pin, FAIL on the pick alone, OK at the head; 5.4.8's
file has no `#line`. Added lines keep CRLF.

**23.3 Stand-in check [L, 2026-12-11 12:47 EST, MSVC 2022 x64].** `test_pact_renewal_5495.py` cuts the OB and DP cases of
both functions verbatim from the fork at a commit into host functions that keep the real ones' local names and their
order (reasons ask `IsPossibleToTradeItem` first, `[ENDCOLOR]` appended at the end); players, teams, the renewal deal and
the localisation are shims. 11 scenarios at each of the two pins and the two heads, 70 steps OK, 0 FAIL (`test-steps.txt`):

| Scenario | Pins | Heads |
|---|---|---|
| DP renewal, the human at 4 pacts with a limit of 3 | possible, no reason | refused, `TXT_KEY_DIPLO_DEFENSIVE_PACT_LIMIT_REACHED(3)` |
| DP renewal, the AI partner over its limit (either side giving) | possible, no reason | refused, `..._LIMIT_REACHED_THEM(3)` |
| DP renewal at the limit (3 of 3, this pact included) or under it | possible | possible (counted once) |
| new DP over the limit / within / with a pact already | refused + limit / possible / refused + `DEF_PACT_EXISTS` | the same |
| OB renewal without the partner's embassy | refused, tooltip `[ENDCOLOR]` only | refused, `TXT_KEY_DIPLO_THEY_NEED_EMBASSY_TT` |
| OB renewal possible / new OB already allowed | possible / refused + `OPEN_BORDERS_HAVE` | the same |

This is a stand-in, not the DLL in a game: no headless or live game ran a renewal over the limit (setting one up needs a
deal at its renewal turn with a lowered limit; the PR's author ran that in his games, 22 renewals refused with the text).

**23.4 Builds and push [L, 2026-12-11].** x64 `build.py --config fast --shorten` (compile and link, no LTO) of both
heads in one plain GAP (#40743, `gap_5495.sh`): 551 head exit 0 in 92 s, 0 errors, 0 unresolved, narrowing gate 797
sites, baseline 809, **0 new**, DLL `921d586a...`, 13,933,568 B; 548 head (`C5_VP_RELEASE=5.4.8`, the 0.1b stubs) exit 0
in 156 s, 0 errors, 0 unresolved, 794 sites, **0 new**, DLL `c5503a62...`, 23,551,488 B; no warning in
`CvDealClasses.cpp` (`build-results.txt`). Both branches pushed to VP64 at 12:52 EST (`push.log`, `ls-remote` read back
at the heads above); `privacy.sh`: identity clean, no local path, internal id or owner name in the new commits. Nothing
upstream (D344): no push, post or comment there.

**23.5 For the next pin change.** The next VP 5.5.1 x64 pin change takes both commits of `task-5495-pact-renewal-551`
(pick `b63b7d58f`, then `#line` `3e1b41ca8`). On a pin whose CvDealClasses.cpp differs from 623567bc1, pick only
`b63b7d58f` (or upstream `788ae0fa3`) and run `line_check_5495.py --fix` again rather than the `#line` commit; when a
pin moves to an upstream base that holds `788ae0fa3`, drop the take. A 5.4.8 take (D410: it is not a crash fix, so the
MC's call) picks `778074b5a` from `task-5495-pact-renewal-548`. The take changes no saved layout; a game changes from
the first DP renewal over a limit. Not done: a game run of a renewal over the limit (the stand-in above only), an LTO
release build, the 32-bit i0 lines (the same code is likely there [I]).

## 24. #13776's `CvLuaUnit::lIsNone` hunk alone (Unit.IsNone reads its argument) on the VP 5.5.1 x64 pin (ticket 5498, 2026-12-11)

Upstream VoxPopuliTeam/Vox-Populi #13776 (schnetziomi5, commit author `Daniel`, merged 2026-12-08 as the squash commit
`0295e0cfc58d664065d7f6a30de03a58dffebe6f`, one parent `6ffb50c37`; read only from upstream master) fixes, among the
UID work, the stack index of every `IsNone`. 5496 needs it: upstream #13689's EUI unit-flag guard `unit:IsNone()` raises
"Invalid instance!" for a live unit on our DLLs (`research/06-tooling-and-workflows/installer-notes.md` section 30;
`upstream-13776-scripting-uids.md` section 6). Evidence and scripts: `server/evidence/5498/`.

**24.1 What was taken, and what not [C].** Of #13776's three hunks in `Lua/CvLuaUnit.cpp` only the middle one:
`GetInstance(L, false)` -> `GetInstance(L, 1, false)` in `CvLuaUnit::lIsNone` (the pin's `GetInstance(lua_State* L,
int idx = 1, bool raise_error = true)` took `false` as index 0 with errors on). The other two hunks of the file (the
`Method` macro and `REGISTER_SCRIPTING_LIBRARY`) are the UID registration, which needs the rest of #13776 (5459's take,
`upstream-13776-scripting-uids.md` section 13). Not taken, on purpose (the ticket and the brief name only the unit's
method; no Lua file of Release-5.5.1 calls any `IsNone`, `git grep` in 5496): the same one-line fix in `CvLuaCity`,
`CvLuaLeague`, `CvLuaPlot`, `CvLuaTeam` (lines 772, 102, 491, 252 at the pin), and `CvLuaArea::lIsNone` (line 61),
where #13776 ALSO inverts the answer (the pin pushes `bExists`, true for a live area; upstream pushes `bDoesNotExist`):
a behaviour change for any mod Lua calling `Area:IsNone()`, so it belongs with the whole take, not here. Nor the
`CvPlayer::nextUnit(const CvUnit*, bool)` count fix (no caller at the pin).

**24.2 The branch [C].** Fork VoxPopuliTeam/VP64, own `--shared` clone `C:/c5-64bit-work/5498/fork` (`mkfork.sh`,
handle identity, D329); new branch **`task-5498-isnone-551`** = the VP 5.5.1 x64 pin `623567bc1` (`deps/dll.lock`,
x64-0.1b9-pins) + one commit **`5981b3456acd7cd55e304984e73c07463e9d3b9d`**: upstream's hunk cut from upstream's own
diff and applied with `git apply` (`pick.sh`; a `cherry-pick` of the squash would conflict across the UID work), author
`Daniel` and the author date of `0295e0cfc` kept, committer the handle, message without a cherry-pick line or any
internal id (D95), naming upstream `0295e0cfc (#13776)`. One line replaced: no VP64 `#line` moves; the file's blob at
the pin is upstream's pre-#13776 blob `cbbc2399d`; LF kept (0 CR at pin and head). `privacy.sh` clean. Pushed
2026-12-11 14:30 EST (`push.log`, ls-remote read back at `5981b3456`). Nothing upstream (D344/D346): no PR, comment or
push there. 5.4.8 does not take it (D410: not a crash fix).

**24.3 Build [L, 2026-12-11 14:27-14:29 EST].** x64 `build.py --config fast --shorten` (no LTO, functional only, never
timed) of the head in one plain GAP (desk 0136 #40826 START, #40827 END; `gap_5498.sh`): exit 0 in 73 s, 0 errors, 0
unresolved, narrowing gate 797 sites, baseline 809, **0 new**; DLL `fc9b6b46e8201e69...`, 13,933,056 B; no warning in
`CvLuaUnit.cpp` (`build-results.txt`).

**24.4 5496's probe against the source [L, offline, 2026-12-11 14:28 EST].** `isnone_probe_5498.py` (5496's probe
form: the server's Lua 5.1, `lua51_x64.dll` `30724d6d...0f1a`, through ctypes) reads `lIsNone`'s `GetInstance` call and
GetInstance's defaults from the fork at a commit and evaluates them as the DLL's template does (`lua_type(L, idx) ==
LUA_TUSERDATA`, the tag compared, the auto-invalidated pointer NULL for a gone unit, "Invalid instance!" when NULL and
`raise_error`), on a userdata of `LuaTaggedAutoPointer`'s x64 shape, at #13689's three call sites, for a live and a gone
unit (`probe.log`):

| Commit | `lIsNone`'s call | live unit, 3 sites | gone unit, 3 sites |
|---|---|---|---|
| pin `623567bc1` | `GetInstance(L, false)` = idx 0, raise | raises "Invalid instance!" | raises |
| `task-5498-isnone-551` | `GetInstance(L, 1, false)` | **false**, the handler goes on | **true**, returns at the guard (IsDead not asked) |

Negative checks: the pin expected as fixed exits 1; an unknown ref exits 2. This is the DLL's logic re-evaluated from its
source text in the server's Lua, not the built DLL called (the method is not exported); no game ran.

**24.5 With 5459 [C, `with_5459.sh`].** 5459's `take/upstream-13776-x64` (`f60fd48a3`: all of #13776, #13824, the
`#line` commit and the fast path, on the same pin) holds the same line. `git merge-tree` of the two branches, either
order: no conflict, and the merged tree equals `f60fd48a3`'s tree (`e91ed750a`). So a pin change that takes 5459's
branch needs nothing from this one; one that does not take #13776 takes `5981b3456`.

**24.6 For the next pin change (the MC's call).** The next VP 5.5.1 x64 pin change takes `5981b3456` (or 5459's branch,
24.5). The installer picks own fixes by VP release only and does not check the packaged DLL's commit, so 5496's
`eui-unitflags-gone` stays `'shipped': False` until then, and **the flip ('shipped' True in
`tools/installer/vp_own_fixes.py`, the table row by `vp_lua_fixes.py`, 5496's `TestNotShipped` turned round, the
installer suites) goes into the SAME commit that moves `deps/dll.lock` onto a commit holding this fix** (MC #40824,
2026-12-11, as 0981 did for 0918). Then the live probe installer-notes.md section 30 names (a unit killed while its flag
is shown, on the product path) is a SLOT on the MC's GO. Not done: a game run, an LTO release build, the 32-bit i0 line
(the same `GetInstance(L, false)` is likely there [I]).

## 25. #13847 (the game-core-thread checks ask "inside the game core update"): the x64 server answers both checks alike; taken onto both VP 5.5.1 pin lines (ticket 5552, 2026-12-12)

Upstream VoxPopuliTeam/Vox-Populi #13847 (JohnsterID, trusted D358; one commit `4a85e882ae47a6463a5fde08d5a91047b7f7aa93`,
merged 2026-12-12 23:58 UTC as `37f3ec5d53c5527fd8c40f7b3cb38363b25eef64`; read from its public diff) replaces
`gDLL->IsGameCoreThread()` by a new `CvGame::IsGameCoreUpdate()` in the checks of #13720 (danger plots, `CvPlayer.cpp`),
#13807 (tactical zones `CvTacticalAnalysisMap.cpp`, unit upkeep `CvTreasury.cpp`, the UI's longest-route map), the
trade-path caches and trade stats of `CvTradeClasses.cpp`, and the surface-approach assert of `CvDiplomacyAI.cpp`. The
reason: with `EnableGameCoreThreading = 0` in `config.ini` the stock EXE runs `Update` on its main thread and answers
`IsGameCoreThread` false always, so none of these values was rebuilt any more, and players with different values of the
setting went out of sync. The new check is `s_dwUpdateThread == GetCurrentThreadId() || gDLL->IsGameCoreThread()`, where
an RAII scope at the top of `CvGame::update()` sets `s_dwUpdateThread` to the calling thread and restores the previous
value at its end. Inputs, commands and line numbers: `server/evidence/5552/acceptance-readonly.txt`.

**25.1 On the x64 server the old and the new check give the same answer everywhere [C, code read 2026-12-12; x64 pin
`623567bc1`, i0 pin `f8326e6d8`, this repository at main `b4911f529`].**

- `CvGame::update()` has one caller on both pins, `CvDllGame::Update` (`ICvGame1::Update`).
- Remote mode (the product): the generated dispatcher of `ICvGame1::Update` wraps the DLL call in
  `SrvRt::EnterUpdate`/`LeaveUpdate` (`proxy/gen/gen_runtime.py`), and `IsGameCoreThread` returns
  `SrvRemote::InUpdate()`, a per-thread depth (`server/src/remote/srv_rt.cpp`, `srv_remote_objects.cpp`). Direct mode
  (headless): the core thread sets a thread-local flag around `pGame->Update()` (`server/src/srv_main.cpp`,
  `srv_ifaces.cpp`); new game, load and map work run on the main thread with the answer false.
- So, in both modes: inside `CvGame::update` both checks are true; inside the `Update` dispatch but outside
  `CvGame::update` (`Exe::AnnounceTunerAfterLoad` before it; `LeaveUpdate`'s feed, digest and turn reads after it, at
  depth 0) the new check equals the old one, because it ORs it; outside `Update` both are false; a `ui`-channel call
  made while an `Update` runs gets false from both (`s_dwUpdateThread` then holds the core service thread's id).
- The EXE's `EnableGameCoreThreading` does not reach the server's answer: the proxy binds the EXE thread whose first call
  is `GetGame` or `Update` to the `core` channel; an `Update` on another channel is logged as a `BINDING` line (fatal only
  with `strict=1`) and still dispatched with `EnterUpdate` on the server thread that serves it. The server answers by
  role in every case, so it never had the stale-data fault, and two VP64 x64 players with different values of the
  setting could not go out of sync through these checks [C from the code; no run].

So the take changes no result on the x64 server; the D24 identity after the pick is expected to hold. Only the engine
call counter `ICvEngineUtility1::IsGameCoreThread` in `server-report.txt` will fall, because inside `CvGame::update` the
first clause answers before the engine is asked (a counter, not game state) [I].

**25.2 For the pick [C].** The `CvTreasury.cpp` hunk does not apply on either pin:
both carry the 0116 form with no thread check there, as for #13807's third commit (14.1). The `CvGame.cpp` context line
(`g_ulTContainerCacheThread = ...` at the top of `update()`) is on both pins. VP64's own speed packages on the x64 pin
keep `gDLL->IsGameCoreThread()` (`CvAStar.cpp` P6, `VP64SpeedDanger.inl`, `VP64SpeedTrade.inl`); on the server they
agree with the new check (25.1), so the take leaves them consistent. The i0 pin (the 32-bit DLL in the EXE) has no speed
packages; there the EXE answers `IsGameCoreThread` itself, so #13847 acts on i0 exactly as upstream intends.
(Corrected 2026-12-12 by the pick, 25.4: on the i0 pin one more hunk does not apply, the one in
`CvGameTrade::ClearTradePathsCacheIfRequested()`: that function is #13679's (the trade path cache per thread, section
21), which only the x64 pin carries. Replaced: "The CvTreasury.cpp hunk does not apply on either pin" as the only
exception.)

**25.3 Not verified (the read-only part; see 25.8 for the pick).** Any run: no build, no game, no D24 run yet; the EXE
with `EnableGameCoreThreading = 0` has never been tried with VP64; no multiplayer game (held).

**25.4 The pick onto both VP 5.5.1 pin lines [C, `server/evidence/5552/pick.sh`, `pick.log`, `verify.log`, 2026-12-12
21:40 EST].** Own `--shared` clone `C:/c5-64bit-work/5552/fork` (`mkfork.sh`, handle identity D329), the pins fetched
by name, upstream master and `pull/13847/head` fetched read only. Upstream's merge `37f3ec5d5` is a squash with the same
patch id as the author's commit `4a85e882a` (`75a1892e`), so the author's commit is the one picked. `git cherry-pick
--no-commit 4a85e882a`; `CvTreasury.cpp` set back to the pin's text (it conflicts on both pins); on i0 the one other
conflict, the incoming `ClearTradePathsCacheIfRequested()` in `CvTradeClasses.cpp` against nothing, resolved by dropping
the incoming function (`resolve_5552.py`, which refuses any other conflict); `git commit -C 4a85e882a` keeps the author
JohnsterID, his author date and his message, to which one line is added naming what was left out; committer the handle,
no cherry-pick line (D95). `CvGame.h` on the x64 pin has a VP64_ package block whose `#line 807` follows the added
declaration, so a numbers-only commit sets it to 808 (`perf/evidence/0986/line_check_0986.py --fix`, 5513's form).
`CvDiplomacyAI.cpp`'s check already fails at the x64 pin (2 of its 14 `#line` lines, 22916 and 22924, are 7 off): the
pick changes no line count there, so it is left as the pin has it (a pin matter, not this take's). The i0 files have no
`#line`. CRLF kept everywhere.

| Branch (new, VP64) | Base | Commits | Head |
|---|---|---|---|
| `take/upstream-13847-x64-551` | VP 5.5.1 x64 pin `623567bc1` (`deps/dll.lock`, x64-0.1b9-pins) | `7b4d6307b` (the pick) + `e37117a21` (`#line`) | `e37117a21efeea15a6ede6637c460c01c38d24c9` |
| `take/upstream-13847-i0-551` | VP 5.5.1 i0 pin `f8326e6d8` (`deps/i0.lock`, i0-0.1b8-u2-h2) | `bca893205` (the pick) | `bca8932058b035f65b9d367679ce60e51a716e25` |

Changed lines against upstream's commit (`compare_5552.py`, multisets of removed and added lines; a patch id cannot be
used because the x64 pin's context differs): x64 = upstream's 52 lines minus exactly the 4 of `CvTreasury.cpp`, nothing
extra; i0 = upstream's minus those 4 and the 2 of `ClearTradePathsCacheIfRequested` (the function's other lines are
context, not changed lines), nothing extra. After the pick no `IsGameCoreThread()` is left in the six touched files on
either head; the remaining ones elsewhere ask which thread owns something (path finder, map, random, Lua bindings, the
EXE layer), as upstream's message says, plus the x64 speed packages of 25.2.

Pushed to VP64 2026-12-12 21:5x EST as new branches (`push.sh`, `push.log`, read back by `ls-remote` at the heads above;
`privacy.sh` clean: identity, no local path, internal id or owner name in the new commits). Nothing on master, pin or
upstream-tracking branches, no PR, nothing upstream (D344/D346). The pins have not moved.

**25.5 Builds [L, 2026-12-12 21:42-21:47 EST, workstation, one plain GAP on desk 0136 (START #42394), each build through
quietlock run, `gap_build.sh`, `gap_build.log`].** No LTO, functional checks only, never timed:

| Build | Command | Result |
|---|---|---|
| x64 take head `e37117a21` | `tools/x64-dll/build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs | exit 0, 0 errors, 0 unresolved, narrowing 797 sites (baseline 809, **0 new**), DLL `d31d0036...` 13,933,056 B, 107 s |
| x64 pin `623567bc1` (the identity run's control) | the same | exit 0, 797 (0 new), DLL `97a245f2...` 13,933,056 B, 95 s |
| i0 take head `bca893205` | the tree's `build_vp_clang.py --config debug` (`server/evidence/0902/build_x86.sh`) | exit 0, link 1.4 s, DLL `04b64569...` 19,922,432 B, 39 s |

The pin's fast DLL differs from 5544's fast build of the same commit (`b0ab37e4...`, 26.5) [I: the build folder's path
is inside the binary, e.g. in assert file names; the repeatability check finds no time stamp].

**25.6 Save identity (D24) on the x64 server [L, 2026-12-12 21:49-21:51 EST, workstation, headless direct mode, MC GO
#42398 (this run stands for the ticket's D24; a release-build D24 is not needed for this take), desk SLOT `--plain`
START #42402, `ident.sh`, `ident-run.log`, `ident-cmp.log`].** A copy of the Release-5.5 reference save HUGE_0350
(SHA-256 `87fbdfec...`, a project save, not an owner's; copy named `5552-HUGE_0350`) played 350 -> 360 by
`run_server.py --load` with VP 5.5.1 data in two copies of 0986's pin server bin (server.exe `ee255619...`), one with the
pin's fast DLL `97a245f2...`, one with the take's `d31d0036...`; `--save-out end`. Both exit 0 (59 s and 57 s), Lua
errors 0, turn 360 reached. Results: `final-summary.txt` IDENTICAL (`e7a04e72...`, 3,678 B), `end.pregame.bin` IDENTICAL
(`998d8121...`), `end.body.bin` (36,798,364 B each) identical except 9 bytes at offsets up to 47, the DLL's version string
the body opens with (`...-102-g623567bc16` against `...-104-ge37117a21e`); from byte 64 on IDENTICAL (`e2ac3217...`).
The two `CvAssert.log`s hold the same two diplomacy-response asserts (Washington), their `CvGame.cpp` line numbers 23
higher on the take (the 23 added lines). So the take changes no game result and no saved field on the x64 server, as
25.1 says.
The engine-call counter `ICvEngineUtility1::IsGameCoreThread` in `server-report.txt` fell from 9,513,335 calls (pin) to
115,932 (take) over the 10 turns, -98.8 %: inside `CvGame::update` the new check's first clause answers before the engine
is asked (25.1's [I], now [L]). The turn loop took 55.4 s against 52.8 s; that is one untimed pair on the workstation
outside a window, an indication only and no speed claim (D40, COMMON 23). Whether 9.4 million fewer server calls in 10
turns is a measurable gain is for a testbed comparison (not asked).

**25.7 The multiplayer note (D398-D405) [C from the code and 25.1; no multiplayer game, HOLD #39025].** VP64
multiplayer runs through the EXE's netcode with every player on the exact same patch and modpack (D398), each machine
with its own x64 server. #13847's desync came from players whose EXEs answered `IsGameCoreThread` differently
(`EnableGameCoreThreading` 1 against 0), so the AI rebuilt danger plots, tactical zones and trade caches on one machine
and not on the other. On the x64 server that answer never came from the EXE's setting (25.1: the server answers by role,
true inside its `Update` dispatch), so two VP64 x64 players could not go out of sync this way before the take, and the
take keeps that: the new check equals the old one there. The take changes no net message, no saved field and no setup
fingerprint input. On the i0 line (the 32-bit DLL, where the EXE answers itself) the take removes the desync between
players with different values, as upstream intends. The take does not rest on an MP test of ours (D400's "once our own
MP tests show they help" is for taking an MP fix without asking): it is a trusted upstream merge (D358) that changes no
x64 result (25.6). Open: an `EnableGameCoreThreading = 0` EXE has never been run with VP64 (25.3).

**25.8 Not verified (the pick).** Release builds and `run_d10.py` (x64 against x86 writer identity; not needed, MC
#42398); the i0 take's DLL in any game (the debug build only links); the x64 take in remote mode (the product path with
the EXE; 25.1 reads it as identical, no run); an `EnableGameCoreThreading = 0` EXE; any multiplayer game (HOLD #39025).
For the next VP 5.5.1 pin move: x64 `e37117a21` (2 commits), i0 `bca893205`. No VP 5.4.8 take: the brief named the two
VP 5.5.1 pin lines; #13847 is no crash fix (D410).


## 26. #13845 (an archaeology choice that needs a slot when none is left) on four pin lines (ticket 5544, 2026-12-12)

Upstream VoxPopuliTeam/Vox-Populi #13845 (JohnsterID, trusted list D358; opened 2026-12-12 22:04 UTC, open, one commit
`da510ba3480bd4ce24cf7bbf33cd8accdb9fa2d1`, parent upstream `3d60b6dcc`, "Keep the dig when its artifact slot is gone
(crash fix)"). One file, `CvCultureClasses.cpp`, +5 lines. A crash fix, so for VP 5.4.8 too (D410). Evidence and
scripts: `server/evidence/5544/`; crash table row K78 in `research/06-tooling-and-workflows/known-crash-causes.md`.

**26.1 The bug [C, source at all four pins and the PR's base].** `CvPlayerCulture::DoArchaeologyChoice(eChoice)`
(`CvCultureClasses.cpp` 2842 at every pin) runs a player's dig choice. For the three choices that store a great work
(`ARCHAEOLOGY_ARTIFACT_PLAYER1`, `_PLAYER2`, `_WRITING`) it asks `GetClosestAvailableGreatWorkSlot(x, y, slot type,
...)` for the housing city and then calls `pHousingCity->GetCityBuildings()->SetBuildingGreatWork(...)` with no NULL
test. That function returns NULL exactly when no city of the player has a free slot of the type (it calls each city's
`GetNextAvailableGreatWorkSlot` until the first success, and every city is tried before one succeeds, since any
`plotDistance` is under `MAX_INT`), which is the same predicate as `CvPlayerCulture::HasAvailableGreatWorkSlot` (each
city's `CvCityBuildings::HasAvailableGreatWorkSlot` is `GetNextAvailableGreatWorkSlot` of the same type) [C]. So a
slot-needing choice made with no slot of its type left reads through a NULL city: an access violation near address 0
(the member offset of `m_pCityBuildings`). By then the function has already changed state: the plot owner's negative
archaeology points (PLAYER1/2/WRITING), `CvGameCulture::CreateGreatWork` (a new great work in the game's list) and, for
PLAYER1 with the WLTKD trait, every city's WLTKD counter.

Who can send such a choice [C unless marked]:

| Caller | Can it choose a slot-needing choice with no slot? |
|---|---|
| The AI after its own dig (`CvPlot.cpp` 13111: `GetArchaeologyChoice` then `DoArchaeologyChoice` in the same call) | No: `GetArchaeologyChoice` returns LANDMARK or CULTURE_BOOST when no art slot and (no written artifact or no literature slot), and PLAYER1/PLAYER2/WRITING only after `HasAvailableGreatWorkSlot` of that type |
| A human through the dig window (Expansion2's `ChooseArchaeologyPopup.lua`, VP ships no other) | The window reads `HasAvailableGreatWorkSlot` for art and writing only in `RefreshList` when it opens (line 97-98) and greys the choices then; the choice is sent by `Network.SendArchaeologyChoice(player, unit index, choice)` and reaches `CvDllNetMessageHandler::ResponseArchaeologyChoice` on every machine of the game, which checks only the player and game state. In multiplayer (simultaneous turns) another player can take the city with the last free slot while the window is open: every machine then runs the choice and stops (the PR's LAN runs: 3 of 3 crashed). In single player the open window holds the turn (`UI.incTurnTimerSemaphore`), so no AI move happens while it is open, and a reopened window reads the slots again [I, strong: by the UI's code; not played] |
| A modded UI, a console or a peer out of step | Yes, in any game (the PR's single-player arm sent each choice with no slot: crash for the second artifact and for writing) |

VP64's own guard from ticket 5132 (section 8: return when `GetNextDigCompleteArchaeologist` finds no finished dig) is in
all four pins just above the new lines; it covers a choice with no dig, not a dig with no slot.

**26.2 The fix [C].** After the slot types are known and before the `switch`, the PR returns when the choice is PLAYER1
or PLAYER2 and the player has no free art-artifact slot, or WRITING and no free literature slot. Nothing is changed then:
the dig stays pending (`SetNumArchaeologyChoices` and `RemoveDigCompletePlot` are not reached), the archaeologist lives,
and the player can open the window again and take the landmark or the culture (DO_NOTHING, LANDMARK and CULTURE_BOOST
are not touched). The test reads only synced state, so all machines of a multiplayer game decide alike; no saved field
changes. With a free slot the function runs exactly as before. `CultureHelpers::GetArtifact(pPlot)` still runs before
the return (as at the pins, it runs for every choice).

**26.3 Branches [C, `pick.sh`, `pick.log`].** Own `--shared` clone `C:/c5-64bit-work/5544/fork` (removed after the merge, 2026-12-12; rebuild from the take/upstream-13845-* branches) (`mkfork.sh`, handle
identity, D329), VP64 pins fetched by name. `git cherry-pick` of `da510ba34` without `-x`: author JohnsterID and the
author date kept, committer the handle, no cherry-pick line (D95). All four clean; `git patch-id --stable` of each =
upstream's (`2088b01c`); `CvCultureClasses.cpp` has no `#line` at any of the four pins (nothing to renumber); CRLF kept
(all lines CR LF before and after).

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13845-x64-551` | VP 5.5.1 x64 pin `623567bc1` (`deps/dll.lock`, x64-0.1b9-pins) | `3dfb2a595c6385927c3d4126d994e99a655753f5` |
| `take/upstream-13845-i0-551` | VP 5.5.1 i0 pin `f8326e6d8` (`deps/i0.lock`, i0-0.1b8-u2-h2) | `a267feae52d7c6bd3c6c786aa1ff9637d351be7f` |
| `take/upstream-13845-x64-548` | the 5.4.8 hotfix line's x64 pin `fd3c5c9c0` (x64-548-0.1b8h1 = beta 8's 40f92d7b6 + 0.1b8h1's fixes, release-builds.md 24) | `d8c97f749fa14b0edb9f387fa04aa7aa37f6ffc1` |
| `take/upstream-13845-i0-548` | the 5.4.8 hotfix line's i0 pin `1664b31c5` (i0-548-0.1b8h1) | `26c251e5dad8595746e3ab2031bed7a5ecae33ec` |

`DoArchaeologyChoice` is text-identical at the four pins (316 lines; 5.4.8's file is 21 lines shorter elsewhere), and
differs from the PR's base only by 5132's guard (`read.sh`, `read.log`). The 5.4.8 heads also apply to beta 8's pin
`40f92d7b6` (`deps/vp-5.4.8/dll.lock`): the file is the same there [C: fd3c5c9c0's 0.1b8h1 fixes do not touch it].

**26.4 No failing-first case headless [C].** Neither headless host has a Lua `Network` table and their net loopbacks carry
only messages the DLL sends itself (section 8.3), and the AI never makes the choice without a slot (26.1), so no headless
game can reach the NULL city. A live reproduction needs a multiplayer game (HOLD #39025: none) or a Lua
`Network.SendArchaeologyChoice` with a finished dig and no free slot on the product path (a SLOT on the MC's GO; not
asked). The fault and the fix rest on the reading above and on the author's runs (MSVC and clang-cl, Release and Debug,
DX11 and DX9; LAN and single player).

**26.5 Builds [L, 2026-12-12 17:54-18:02 EST, workstation, one plain GAP on desk 0136 (#42147 START), each build
through quietlock run, `gap_build.sh`].** No LTO, functional checks only, never timed:

| Build | Command | Result |
|---|---|---|
| x64-551 head `3dfb2a595` | `build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs | exit 0, 0 errors, 0 unresolved, narrowing 797 sites (baseline 809, **0 new**), DLL `5ce4108c...` 13,933,056 B, compile 70 s |
| x64-548 head `d8c97f749` | the same with `C5_VP_RELEASE=5.4.8`, the 0.1b stubs | exit 0, 0 errors, 0 unresolved, narrowing 794 (**0 new**), DLL `a91612bb...` 23,552,512 B |
| x64 pin `623567bc1` (the identity run's control) | as x64-551 | exit 0, 797 (0 new), DLL `b0ab37e4...` 13,933,056 B |
| i0-551 head `a267feae5` | the tree's `build_vp_clang.py --config debug` (`server/evidence/0902/build_x86.sh`) | exit 0, cpps 28 s, link 1.2 s, DLL `5727d4ad...` 19,921,920 B |
| i0-548 head `26c251e5d` | the same | exit 0, DLL `6dba82f2...` 26,644,480 B |

The x64 head's `CvCultureClasses` warnings are the pin's two (lines 120 and the header's 67), none on the new lines.
Builds were kept in `C:/c5-64bit-work/5544/fast-*` and the worktrees' `clang-output/Debug` (removed after the merge, 2026-12-12; rebuild from the take/upstream-13845-* branches).

**26.6 Game identity on a save with digs [L, 2026-12-12 18:23-18:26 EST, workstation, headless, MC GO #42126, desk 0136
SLOT (`--plain`, note #42201) #42206-#42207, `ident.sh`, `ident-cmp.log`].** A copy of the Release-5.5 reference save
HUGE_0350 (SHA-256 `87fbdfec...`, a project save, not an owner's) played 350 -> 358 by `run_server.py --load` with VP
5.5.1 data (`Release-5.5.1.json`; the game folder is the test-data copy, read in place, never the Steam install) in two
copies of 0986's pin server bin (server.exe `ee255619...`), one with the pin's fast DLL `b0ab37e4...`, one with the
take's `5ce4108c...`; `--save-out end`; the read-only census probe `probe_5544.lua`. Both exit 0 (55 s and 49 s, Lua errors
0, 243 updates). The probe shows digs finishing every turn on both arms alike: archaeologists 11 -> 6, visible sites
41 -> 34, hidden 12 -> 9, landmarks 5 -> 8, great works held 120 -> 129, so the AI's `DoArchaeologyChoice` ran about ten
times through the new check; no player was ever left with an archaeologist and no free artifact slot (so the check never
returned). Results: `final-summary.txt` IDENTICAL (`fb8b83da...`), `end.pregame.bin` IDENTICAL, the probe's 9 lines
IDENTICAL, `end.body.bin` (36,729,766 B) identical except 11 bytes at offsets 35-47, which are the DLL's version string
the body opens with (`0.1b5h3-102-g623567bc16 Clean` against `0.1b5h3-103-g3dfb2a595c Clean`); from byte 64 on IDENTICAL
(`dae2e61a...`). The two `CvAssert.log`s hold the same two asserts (a diplomacy response for Washington), apart from the
time. So the take changes no game result and no saved field on a game with archaeology [L], as the reading says (26.2).
Not run: `run_d10.py` (x64 against x86 writer identity and cross-load: it needs release builds; the brief allows fast
builds only); a game where a player has no free slot when a dig ends (the AI then picks LANDMARK, never reaching the
check); the 5.4.8 and i0 DLLs in a game.

**26.7 A side finding: "closest" slot is the first city with one [C].** `GetClosestAvailableGreatWorkSlot` passes its own
`eBuildingClassReturned` and `iSlotReturned` (both -1) to each city's `GetNextAvailableGreatWorkSlot`, whose body runs
only `if (eBuildingClass && iSlot)`. After the first city with a free slot, `iSlotReturned` is that slot's index,
usually 0, so every later (nearer) city's call returns false at once: the artifact goes to the first city in the
player's city order that has a free slot in its slot 0, not to the nearest one. Game rule only (where an artifact is
housed), stock and VP64 alike, untouched by #13845; an upstream note is the owner's call (D344).

**26.8 Correction to section 8.4 [I, strong].** 5132's live archaeology arms sent `Network.SendArchaeologyChoice(0, 0)`
and `(0, 1)` and both refusals logged choice 0. The stock window calls the binding with THREE arguments (player, unit
index, choice; `ChooseArchaeologyPopup.lua` `OnConfirmYes`), and the DLL's handler takes no unit, so the second
argument was a unit index and the choice was absent (0) both times. *Replaces 8.4's "unexplained ... [I]" (2026-12-12).*

**26.9 For the next pin change, and what is not verified.** The next VP 5.5.1 pin change takes `3dfb2a595` (x64) and
`a267feae5` (i0) with #13734, 5498, 5459, 5496 and 5504 (the ticket's list); a 5.4.8 hotfix take (D410: a crash fix)
takes `d8c97f749` and `26c251e5d`. No `#line` and no saved field, so no package or save-format step. If upstream changes
the PR before its merge, the branches follow it (re-pick, patch id against the new head); when a pin moves onto an
upstream base that holds the merged commit, drop the take. Not verified: a run of the fault or the fix's return (no
headless path, no multiplayer game under HOLD #39025; a live Lua `Network.SendArchaeologyChoice` with a finished dig and
no free slot on the product path would show both, a SLOT on the MC's GO); release (LTO, PGO) builds and `run_d10.py`;
the 5.4.8 and i0 DLLs in any game (compile and link only).

## 27. Beta 10's DLL pin batch: the take branches of 5544, 5552, 5498 and 5513, 0.1b8h1's DLL fixes and #13831 on new VP 5.5.1 pins, and #13845 on a 5.4.8 hotfix line (ticket 5562, 2026-12-13)

Evidence and scripts: `perf/evidence/5562/` (runbook, the 5562 paragraph). Fork VoxPopuliTeam/VP64, own `--shared`
clone `C:/c5-64bit-work/5562/fork` (handle identity, remote `vp64`).

**27.1 A gap in beta 9's pin [C, `inspect.log`, 2026-12-12 23:4x].** The x64 pin `623567bc1` (x64-0.1b9-pins) does NOT
hold 0.1b8h1's DLL fixes: `fix-5466-notification-bound-x64` (2 commits), `task-5475-checkstack-551`,
`task-5478-unit-after-kill-551` (#13833) and `fix-5477-advisor-stale-x64` all sit ON `623567bc1`, and 0.1b8h1 itself was
built from picks of them onto beta 8's `22a12e2bc` (release-builds.md 24). The same holds for i0: `i0-0.1b8h1`
`5f113f9cb` = `f8326e6d8` + the five. A pin batch from `623567bc1` that names only the new takes would ship without them
(D223); the MC added them (#42577), and #13831 (`task-5495-pact-renewal-551`, 23.5).

**27.2 The branches [C, `branch.log`, `branch-extra.log`, `verify.log`, `privacy.log`].** `git cherry-pick --ff` of each
source branch's own commits over its pin, in this order; no -x (D95), author and author date kept, committer the handle.
Every pick clean; every patch id (`--stable`) equal to its source commit's; each head's tree equal to the tree of a
`merge-tree --write-tree` chain of the source heads onto the pin (no pick lost or doubled).

| Branch (new, local until the MC's word) | Base | Commits | Head |
|---|---|---|---|
| `x64-0.1b10-pins` | `623567bc1` | 5544 `3dfb2a595` (taken as is) + 5552 (pick + `#line`) + 5498 `5981b3456` + 5513 (#13734, #13849, #13844, #13846, #13842, #13838, #13839, `#line`) + 5466 (2) + 5475 + 5478 + 5477 + 5495 (pick + `#line`) = 19 | `4035ac8464d8e28045c637bfed5fb633a2908313` (Release-5.5-162-g4035ac8464, fingerprint `b9c0258b...` 508 files) |
| `i0-0.1b10-pins` | `f8326e6d8` | 5544 `a267feae5` (as is) + 5552 + 5513 (7) + i0-0.1b8h1's five = 14 | `24c74daf64172235e4e69d34e016815bf15b0672` (Release-5.5-114-g24c74daf64, `81c2a8fe...` 486 files) |
| `x64-548-0.1b8h2` | 5.4.8 hotfix line `fd3c5c9c0` | 5544's -548 take only (D410) | `d8c97f749` (the take commit itself) |
| `i0-548-0.1b8h2` | `1664b31c5` | 5544's -548 take only | `26c251e5d` (the take commit itself) |

5498: the take is its own `task-5498-isnone-551` (one line), not `take/upstream-13776-x64` (5459's whole #13776, not in
this batch; MC #42577). No `#line` file is touched by two takes (`files.log`), so each take's own `#line` commit stays
valid; `line_check_0986.py` at the x64 head: OK in CvGame.h, CvTacticalAI.cpp/.h, CvTacticalAnalysisMap.cpp,
CvTradeClasses.cpp, CvDealClasses.cpp; CvCity.cpp (2 of 4 lines, -14) and CvDiplomacyAI.cpp (2 of 14, -7) fail exactly
as at `623567bc1` (a pin matter, 25.4; the batch moves neither). The branch names of the 5.4.8 line are this ticket's
proposal (0.1b8h1's form); the MC may rename before the push.

**27.3 What the pin feeds [C/L, 2026-12-13].** (a) `deps/dll.lock`, `deps/i0.lock`: moved in the batch's last commit.
(b) Purity: derive at the head 170 kept, 0 dropped; `AUDITED_AT` moved; re-baselined, `cmp_baselines` 170 identical (60
with moved lines); `gen_pure_list --check` OK; `test_purity_drops` 19 passed (5.5), 18 + 1 skipped (5.4.8)
(`purity.log`). (c) `proxy/model` (`regen_model --write`): DIFFERENT (82) = time, source path, commit and moved lines
(CvLuaPlayer.cpp +1 line from 5466/5477 above most Lua methods); policy table and generated runtime EQUAL
(`model-report.txt`). (d) The i0 `-ia` instruments patch: `ia-f8326e6d8.patch` fails two hunks on the new i0 pin
(CvGame.cpp hunk 5: update() now opens with #13847's `UpdateThreadScope`; CvTacticalAnalysisMap.cpp hunk 2: the
condition reads `CvGame::IsGameCoreUpdate()`); resolved with both sides kept (`ia_resolve_5562.py`, 5381's form) as
`perf/evidence/5562/ia-24c74daf6.patch` (SHA-256 `16aab7c0...`), `iapatch.py` 1 of 1 apply, 26 files; it belongs in
`tools/release/ia/` with a README row at the pin move (not in this ticket's touches). (e) `test_pin_defaults`' x86 release
folder test names `i0ship-24c74daf` once the i0 release is laid out. (f) The DB import coverage test on the head's fast
DLL: 3 passed. (g) 7010's baselines (turn-time numbers in PERFORMANCE.md and turn-time-baselines.md): taken on older
pins and labelled so; 5513 changes AI play (its oldpc grade A, ai-turn-time-5513.md), so a new-pin turn-time baseline is
open (a testbed series, not asked here). (h) The 5.4.8 hotfix line has no lock of its own in the repository
(`deps/vp-5.4.8/dll.lock` names beta 8's `40f92d7b6`; 0.1b8h1's pins live in its take's descriptor): the next 5.4.8 hotfix
take names `d8c97f749` / `26c251e5d`.

**27.4 Builds [L, workstation, light under OWNER PLAYS #42550, below normal].** x64 fast of the head (GAP #42591,
`--jobs 6`; the MC's rule #42572 is `--jobs 4`, kept from then on): 0 errors, 0 unresolved, narrowing gate 796 sites,
baseline 809, 0 new, 13 gone; DLL `913763f6...` 13,934,592 B; compile 96 s. i0 debug: `24c74daf6` `6a0e17cc...`
19,911,680 B (41 s); `26c251e5d` `bdfda077...` 26,646,016 B (51 s).
LTO links [L, workstation, after the lift #42630, LTO #42645-#42652, 2026-12-13 05:03-05:23 EST, below normal, one at
a time]: x64 pgo-instr of 4035ac846 `9DEE4F78...` 31,925,248 B (300 s); i0 release `24c74daf6` `01fcb5f8...` 12,162,048 B
(218 s, link 179 s) and `26c251e5d` `b0458e89...` 17,162,752 B (272 s, link 217 s), both `clang-output/Release` in their
worktrees; x64 5.4.8 release `d8c97f749` (no PGO on 5.4.8, `--unlocked`, 0.1b stubs) `7536a3b8...` 23,737,856 B, 0
errors, 0 unresolved, narrowing 794 (baseline 809, 0 new, 15 gone), link 295 s.

**27.5 No save-format change from upstream master [C, `save_compat_5562.sh`, `save-compat.log`, 2026-12-13 01:0x].**
Upstream closed #13851 unmerged because upstream master no longer loads VP 5.5/5.5.1 saves: #13736 (`62d05b2d6`,
"Better Lakes": new resource, feature and improvement rows mid-list) and #13781 (`5dadb5c69`, plot yields stored in 16
bits). Against upstream master `d092acf08`: neither is an ancestor of any of the four batch branches or of their pins;
no new commit of the batch has either's patch id (`--stable`) or names it; and the plot yield array is `uint8*
m_aiYield` at all four heads (upstream master: `uint16*`). The batch shares files with them (#13736: CvCity.cpp via
5478, CvPlot.cpp via #13734; #13781: CvPlot.cpp via #13734) but depends on neither: every pick applied cleanly on pins
without them and the heads compile (27.4). The proof of save compatibility stays the D24 test on a 5.5.1 save (D239).

**27.6 Identity [L, workstation, SLOT #42641-#42644, 2026-12-13 04:56-05:02 EST, headless `run_server.py --load`, fast
DLLs, Release-5.5.1 data for the 5.5 pairs and Release-5.4.8 for p548, copies of the reference saves
`Release-5.5-HUGE_0350` / `Release-5.4.8-HUGE_0350` 350 -> 358, `ident_5562.sh`, `ident-cmp.log`].** Each pair's
`final-summary.txt`, `end.pregame.bin` and end body (after its version string) are byte-identical, 0 Lua errors:
p5498 (pin 623567bc1 against 5498 alone, 5981b3456): summary `fb8b83da`, body `28bd89e4` (36,729,713 B), so #13776's
`lIsNone` hunk changes nothing in AI play; pbatch (5513's branch 186ba30dc against the head 4035ac846): summary
`99085b0a`, body `09101b6f` (36,722,002 B), so the head's other picks (5544, 5552, 5498, 0.1b8h1, 5495) leave the
5513 game as it was; p548 (fd3c5c9c0 against d8c97f749): summary `7de52dfb`, body `d31ba9f6` (37,935,526 B). 5513
itself changes AI play (its own grade A), so pin against head is not identical and is not compared. Trap: the body opens
with a length-prefixed describe string (u32 at offset 20, text at 24); a worktree build reads the tag form
(`Release-5.5-162-g...`) where a plain copy reads `0.1b5h3-...`, so a fixed-offset compare from byte 64 reports
millions of differing bytes when the two describes differ in length. `ident_5562.sh cmp` now skips the string by its
length.

**27.7 PGO profile [L, D338 record, 2026-12-13 05:23-05:25 EST].** Trained on the WORKSTATION, not a testbed (MC #42643:
account B, which grants testbed jobs, was in a usage stop): one headless SLOT (#42653) through quietlock run, below
normal, untimed, by `perf/evidence/5562/train_5562.py` (tools/x64-dll/pgo/train.py's three runs and merge, unchanged
except that its Release-5.5-save / Release-5.5.1-run check is not applied, as 5423's testbed job did not apply it), on
copies of the reference saves under `C:/c5-64bit-work/5562/train-saves`, VP 5.5.1 data. pgo-instr DLL `9dee4f78...`;
G `VP55-HUGE_0350-B` 350->355 33 s, L `HI-0771-LC21B55-T200` 200->210 31 s, S continents-standard fixed seed 0->50
12 s, all passed, 0 Lua errors. Profile `vp64-4035ac846.profdata` SHA-256
`c76009b53815ccef60bfe05ca1af6fef44abb0a825ca4add14984158a2d59ad0`, 7,433,232 B, 30,170 functions (5423's on
623567bc1: `71f784ac...`, 7,434,984 B, 30,175), LLVM 19.1.7; kept as `<pgo_dir>/vp64-4035ac846.profdata`
(`C:/c5-64bit-work/keep/pgo`), named in `deps/dll.lock` and `tools/x64-dll/pgo/pgo.lock`. The release that ships this
pin attaches this file and its hash (D338).
The release-pgo link of 4035ac846 with it (LTO #42655-#42656, 05:25-05:30 EST, plain source copy, fingerprint
matched): DLL `033dfb72eb4fcaab22a6508a813112dfec6f221b564312ea0116f7e993f75d0f` 17,229,312 B, 0 errors, 0 unresolved,
narrowing 796, unmatched 0 of 30,170 functions (threshold 1 %), every PGO diagnostic 0, link peak 9.6 GB private.
i0 release layouts for the MC's `<pins_dir>`: `C:/c5-64bit-work/5562/layouts/i0ship-24c74daf` (named by the moved
`release` line of `deps/i0.lock`) and `layouts/i0ship-26c251e5` (the 5.4.8 hotfix line's, for its take if wanted). The
5.4.8 i0 26c251e5d takes `ia-5d18d3d6c-4968.patch` by base (`iapatch.py` 1 of 1, 28 files); note that `iapatch.py
--commit` wants the full 40-hex id with a `--shared` clone (a 12-hex prefix reported "no such commit").

**27.8 D24 [L, workstation, headless, `run_d10.py --games tiny,standard --allow-subset --jobs 1`, 2026-12-13].** 5.5.1
05:31-05:48 EST: x64 release-pgo `033dfb72...` of 4035ac846 in server.exe `ee255619` against the i0 release `01fcb5f8...`
of 24c74daf6, VP 5.5.1 data: PASS, parts 1-3, tiny and standard (`perf/evidence/5562/d24-551-report.txt`). 5.4.8
05:48-06:13 EST: x64 release `7536a3b8...` of d8c97f749 in beta 8's 5.4.8 VP64Server.exe `fe8fe2ea` against the i0
release `b0458e89...` of 26c251e5d, VP 5.4.8 data: PASS, parts 1-3 (`d24-548-report.txt`). The huge game was not run
(subset, as 5423). With 27.5 this is the save compatibility proof of the batch (D239). The four branches were pushed
to VP64 on the MC's word (#42661) after both passed.

## 28. #13859 (TContainer clears its lookup cache after an item is deleted, not before) on beta 9's two VP 5.5.1 pins (ticket 5563, 2026-12-13)

Upstream VoxPopuliTeam/Vox-Populi #13859 (JohnsterID, trusted list D358; PR head `e2448600747561fd323cee95e346a96e3aac776c`
on upstream `3d60b6dcc`; merged 2026-12-13 19:10 UTC as the squash `1301e9ec563e6e325cbd6c7212a73aa18ac753ec`, one
parent `d092acf08`, "Clear the lookup cache after an item is deleted, not before"). One file, `TContainer.h`, +9 -7.
`git patch-id --stable` of the squash = the PR head's = `5566d264`. Evidence and scripts: `server/evidence/5563/`
(runbook: the take form of 5544, section 26).

**28.1 The cache and the order [C, source at both pins and the PR's base].** #13396 gave `TContainer<T>::Get(iID)` a
64-slot direct-mapped cache (`m_cache[iID & 63]`: ID and pointer) used only on the thread `CvGame::update` records in
`g_ulTContainerCacheThread` (the game-core thread; the x64 pin reads the thread id from `gs:[0x48]`, the x86 forms from
`fs:[0x24]`). A Get that misses fills the slot from `m_items`. At the pins `Remove(iID)` runs `ForgetCached(iID)`, then
erases the pointer from `m_order`, then `delete m_items[iID]` (the item's destructor), then erases the map entry;
`RemoveAt(i)` the same without the `m_order` step first. So a `Get(iID)` of the same ID made on the game-core thread
from inside the destructor still finds the item in `m_items` and caches its pointer again; the map entry then goes,
and every later `Get(iID)` on that thread returns the freed pointer from the cache instead of NULL (until the slot is
overwritten by another ID with the same low 6 bits). The fix deletes and erases first and calls `ForgetCached(iID)` last,
so nothing a destructor caches survives. `RemoveAll` (deletes everything, then `ClearCache()`) and `Add` / `Load`
(which forget the new ID) are unchanged and already safe. No saved field, no game rule.

**28.2 Who could look an item up from its own destructor [C, x64 pin 4035ac846 unless marked].** The containers are
`CvPlayer::m_cities` / `m_units` / `m_armyAIs` and `CvMap::m_areas` / `m_landmasses` / `m_continents` / `m_rivers`;
`Remove` is called by `CvPlayer::deleteCity` / `deleteUnit` / `deleteArmyAI` and `CvMap::deleteArea` / landmass / river
deletes; `RemoveAt` has no caller. No destructor at the pin makes such a lookup: `~CvUnit` (`FSerialization` list,
`gDLL->GameplayUnitDestroyed` on a `CvDllUnit` wrapper of `this`, `plotManager().RemoveUnit` by IDInfo, `uninit`),
`~CvCity` (`CvCityManager::OnCityDestroyed` walks its own map by pointer, `uninit` clears members; the destructors and
`Uninit` of the parts it deletes, in `CvBuildingClasses`, `CvCityStrategyAI`, `CvCityCitizens`, `CvReligionClasses`,
`CvCityEspionage`, `CvCultureClasses` and `CvEmphasisClasses`, call no `getCity` / `getUnit` / `getArmyAI`), `~CvArea`
(`uninit`) look up nothing by ID. `~CvArmyAI` calls `ReleaseAllUnits` -> `RemoveUnit(unit, false)` ->
`CvAIOperation::UnitWasRemoved(GetID(), slot)`, which DOES call `getArmyAI(iArmyID)` (`CvAIOperation.cpp` 861) for an
operation gathering, moving or at its target; that is the one path of this kind, but the only deleter,
`CvArmyAI::Kill`, runs `ReleaseAllUnits` before `deleteArmyAI`, so the destructor finds no used slot and makes no call.
On the x64 server the `GameplayUnitDestroyed` handler (`server/src/remote/srv_remote_objects.cpp`) reads only the
passed unit's `GetOwner` / `GetID` and forwards the call to the EXE, whose handler uses the unit's getters
(`proxy-design.md`, slot 149) [I: no ID lookup recorded]. So, as the ticket says, no known caller today on VP64 either:
the take is defensive (a later destructor or engine callback that looks itself up would otherwise leave a dangling
pointer in the cache). The PR's report of one crash in four Huge games with a test DLL is the author's, not reproduced
here.

**28.3 The 5.4.8 hotfix line: nothing to take [C, `read.log`].** `TContainer.h` at `x64-548-0.1b8h2` `d8c97f749` and
`i0-548-0.1b8h2` `26c251e5d` (blob `b749f252`, 282 lines) has no lookup cache (#13396 is not on the 5.4.8 line: no
`m_cache`, no `ForgetCached`): `Remove` deletes and erases with nothing cached, so the fault cannot exist there. No
5.4.8 branch (D410: crash fixes only, and here there is nothing to fix).

**28.4 Branches [C, `pick.sh`, `pick.log`, `privacy.log`].** Own `--shared` clone `C:/c5-64bit-work/5563/fork`
(`mkfork.sh`, handle identity, D329). `git cherry-pick` of the squash `1301e9ec5` without `-x`: author JohnsterID and
the author date kept, committer the handle, no cherry-pick line (D95). Both clean; patch id = upstream's (`5566d264`);
no `#line` in `TContainer.h` at either pin; CRLF kept. The i0 pin's file is the PR base's blob (`80f789ee`); the x64
pin's differs from it only by its TEB thread-id lines (6 lines near line 40), outside the PR's hunks.

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13859-x64-551` | beta 9's VP 5.5.1 x64 pin `4035ac846` (`deps/dll.lock`, x64-0.1b10-pins) | `15e7d778b3041408c588ac1193853f94d6716d84` |
| `take/upstream-13859-i0-551` | beta 9's VP 5.5.1 i0 pin `24c74daf6` (`deps/i0.lock`, i0-0.1b10-pins) | `7934dad31046b986e698967cf364663fa0103e23` |

Both branches were pushed to VP64 as new branches after the builds below passed and `privacy.sh` (fork_identity check
and the grep) was clean (`push.log`, 2026-12-13 14:58 EST).

**28.5 Builds [L, 2026-12-13 14:50-14:57 EST, workstation, one plain GAP on desk 0136 (START #42817), each through
quietlock run, `gap_build.sh`].** No LTO, functional checks only, never timed:

| Build | Command | Result |
|---|---|---|
| x64-551 head `15e7d778b` | `build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs | exit 0, 0 errors, 0 unresolved, narrowing 796 sites (baseline 809, **0 new**, 13 gone), DLL `fca306bd...` 13,934,592 B, compile 98 s |
| x64 pin `4035ac846` (the identity run's control) | as x64-551 | exit 0, 796 (0 new), DLL `cfab4443...` 13,934,592 B |
| i0-551 head `7934dad31` | the tree's `build_vp_clang.py --config debug` (`server/evidence/0902/build_x86.sh`) | exit 0, link 3.8 s, DLL `ebc397dc...` 19,910,144 B |

**28.6 Identity [L, 2026-12-13 14:57-15:00 EST, workstation, headless, desk 0136 SLOT (`--plain`) START #42852,
`ident.sh`, `ident-cmp.log`].** A copy of the Release-5.5 reference save HUGE_0350 (SHA-256 `87fbdfec...`, a project
save, not an owner's) played 350 -> 358 by `run_server.py --load --save-out end` with VP 5.5.1 data in two copies of
0986's pin server bin (server.exe `ee255619...`), one with the pin's fast DLL `cfab4443...`, one with the take's
`fca306bd...`. Both exit 0 (93 s and 91 s), 0 Lua errors. `final-summary.txt` IDENTICAL (`99085b0a...`, 3,678 B),
`end.pregame.bin` IDENTICAL (`593ed2c5...`), `end.body.bin` (36,722,055 B) identical after its length-prefixed version
string (`0.1b5h3-121-g4035ac8464` against `0.1b5h3-122-g15e7d778b3`; the 11 differing bytes are that string), the rest
`09101b6f...` 36,722,002 B. These are the same hashes as 5562's pbatch arm at the same pin (27.6), so the run reproduces
the pin's game. Every unit consumed or killed in those eight AI turns (settlers founding, upgrades, combat) goes through
`CvPlayer::deleteUnit` -> `TContainer::Remove`, the changed function [C, code path; the count was not taken]. So the
take changes no game result and no saved field [L], as the reading says (28.1).

**28.7 D24.** The x64 release-pgo link of the take [L, 2026-12-13 16:00-16:06 EST, LTO START #42938 / END #42944,
`lto.sh rel`, `build.py --unlocked --config release-pgo`, the locked profile `vp64-4035ac846.profdata` `c76009b5...`]:
exit 0, 0 errors, 0 unresolved, narrowing 796 (0 new), every PGO diagnostic 0, 0 of 30,170 functions unmatched; DLL
`a45f2e7bd8e248546f5eac044fee867a70d9e63678d55bb4de64ed0d6602f43b` 17,229,312 B, link 381 s in all. build.py's retrain
rule warns, as for any source other than the trained pin: a release built from a pin that holds the take retrains (D338).
The i0 release link (START #42945) was stopped after 12 s by its own pid under the MC's DESK HOLD #42912 (END #42946);
the i0 link and the D24 SLOT have the place `impl-5563 LTO 5563`, `impl-5563 SLOT 5563` in the MC's hold order #43077;
an OWNER PLAYS hold (#43127, 19:20) stopped all LTO and SLOT starts with that place hours away, so the ticket was
handed back at 19:5x with D24 NOT RUN. To finish: remove `C:/c5-64bit-work/5563/STOP`, then from a worktree with main's `desk_slots`, `bash <copy of
server/evidence/5563/chain.sh> C:/c5-64bit-work/5563 600` (it skips the done x64 link, runs the i0 release link and then
`d24.sh`, each when desk_slots clears it, START / --after-start / END inside; about 5 + 20 min).

**28.8 For the next pin change, and what is not verified.** The next VP 5.5.1 pin change takes `15e7d778b` (x64) and
`7934dad31` (i0); when a pin moves onto an upstream base that holds `1301e9ec5`, drop the take. No `#line`, no saved
field, no package. Not verified: a run of the fault (no caller exists to drive it, 28.2); D24 of the take (28.7: not run
yet; the identity run 28.6 shows no change in the saved game against the pin, whose own D24 passed in 27.8).
A desk finding (2026-12-13 16:00): `desk_slots.py` before ticket 5573 read the MC's free-text DESK HOLD #42912 as
nothing and cleared an LTO under it; 5573 (main 2760fba19) adds the hold order form, which it reads.


## 29. #13866 (a city's longest potential trade route follows each turn's value) on beta 9's two VP 5.5.1 pins (ticket 5580, 2026-12-13)

Upstream VoxPopuliTeam/Vox-Populi #13866 (JohnsterID, trusted list D358), "Keep the longest trade route of a city up to
date": one commit `7542cbc9984a9a821fe9d8f03a43e4350beefc0d` on upstream `d092acf08`, `CvTradeClasses.cpp` +1 -1,
`git patch-id --stable` `790dffef`. **Still open when taken** (2026-12-13 22:2x EST): the take is the PR head's commit;
when upstream merges, compare the merged commit's patch id with `790dffef` (a squash of this one commit keeps it).
Evidence and scripts: `server/evidence/5580/` (5563's form, section 28).

**29.1 The fault [C, both 5.5.1 pins and the PR's base].** `CvGameTrade::SetLongestPotentialTradeRoute(iValue, iCityID,
eDomain)` stored with `longestRoutes[iCityID].insert(std::make_pair(eDomain, iValue))`; `std::map::insert` leaves an
existing key alone, so only the first value per city and domain after the map was empty was ever kept. The map
(`m_aiLongestPotentialTradeRoute`, and since #13679's thread split its UI-thread copy `m_aiLongestPotentialTradeRouteUi`,
the same line serves both) starts empty in every process and on every load, and nothing clears it. The setter's one
caller is `CvPlayerTrade::UpdateFurthestPossibleTradeRoute` (land and sea for every city of a player), run by
`CvGameTrade::UpdateTradePathCache`, which rebuilds a major player's path cache at most once a game turn, on demand
(the AI's `CvTradeAI::GetAvailableTR` and the two path look-ups at lines 280 and 297 of the x64 pin): it computes the
longest valid international route of the city (at the x64 pin also by VP64's TR7 fast walk, ticket 4808, which ends in
the same setter). The one reader is `CvPlayerTrade::GetTradeConnectionDistanceValueModifierTimes100`: the gold of an
international (or gold internal) route is cut by `100 - 100 * length / longest`, at most 50 %; it feeds the route
yield sums (ten call sites in `CvTradeClasses.cpp`), the AI's route choice and Lua's
`Player.GetTradeConnectionDistanceValueModifierTimes100` (the trade screens). So with the bug the cut used the value
from the first turn after the start or load; a save and load, or a player who joins a running multiplayer game, starts
from a newer value than the machines that kept playing, which changes route gold and can change AI routes (the PR's
LAN test: out of sync 12 turns after a rejoin). The fix assigns (`longestRoutes[iCityID][eDomain] = iValue`).

**29.2 Save format (D239) [C].** `CvGameTrade::Serialize` visits `m_aTradeConnections`, `m_routesPerPlayer`,
`m_aaiTechDifference`, `m_aaiPolicyDifference` and `m_iNextID` only; neither longest-route map is saved or loaded, and
the take adds no field. Saves are unchanged in form: the take does not belong to 5574.

**29.3 The 5.4.8 hotfix line: not taken [C].** `x64-548-0.1b8h2` `d8c97f749` and `i0-548-0.1b8h2` `26c251e5d` (one
blob, `b5d86d02`) have the same `insert` (one map, no UI copy, so the PR would not apply as is). The desync needs
machines that built the map at different times (a rejoin, a hot join); a game whose machines start or load together
stays in sync every turn. D398-D405 take a multiplayer fix onto 5.4.8 only for a crash or a desync every turn, so no
5.4.8 branch.

**29.4 Branches [C, `pick.sh`, `pick.log`, `privacy.log`].** Own `--shared` clone `C:/c5-64bit-work/5580/fork`
(`mkfork.sh`, handle identity). `git cherry-pick` of `7542cbc99` without `-x`: author JohnsterID and the author date
kept, committer the handle, no cherry-pick line (D95); both clean. The changed line is line 113 (x64) / 110 (i0), before
the x64 pin's first `#line` (528), so nothing to renumber. x64: patch id = upstream's. i0: the two changed lines are
upstream's byte for byte, but the patch id differs (`debb112b`) because the hunk's trailing context differs: the i0 pin
lacks #13679's `ClearTradePathsCacheIfRequested` that follows the setter at upstream and on x64 (ticket 5423 took #13679
onto x64 only, section 21).

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13866-x64-551` | beta 9's VP 5.5.1 x64 pin `4035ac846` (`deps/dll.lock`, x64-0.1b10-pins) | `6c2503a7e177c478004cb5cb90a7357bbb0bc310` |
| `take/upstream-13866-i0-551` | beta 9's VP 5.5.1 i0 pin `24c74daf6` (`deps/i0.lock`, i0-0.1b10-pins) | `3a2d7701134ecc786291c718751e740420e94a73` |

Both branches were pushed to VP64 as new branches after the builds below passed and `privacy.sh` (fork_identity
check and the grep) was clean (`push.log`, 2026-12-14 01:41 EST).

**29.5 Builds [L, 2026-12-14 01:38-01:41 EST, workstation, one plain GAP on desk 0136 (START #43361, MC hold
#43271), each through quietlock run, `gap_build.sh`, `gap.log`].** No LTO, functional checks only, never timed:

| Build | Command | Result |
|---|---|---|
| x64-551 head `6c2503a7e` | `build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs | exit 0, 0 errors, 0 unresolved, narrowing 796 sites (baseline 809, **0 new**), DLL `c9ba11cb...` 13,934,592 B, compile 62 s |
| probe `424117a1f` (the x64 pin + `probe.patch`, local only, never pushed) | as x64-551 | exit 0, 796 (0 new), DLL `e47dd34d...` |
| i0-551 head `3a2d77011` | the tree's `build_vp_clang.py --config debug` (`server/evidence/0902/build_x86.sh`) | exit 0, link 1.0 s, DLL `0357e050...` 19,911,680 B |

The pin's own fast DLL was not rebuilt: 5563's `cfab4443...` (section 28.5) is the same pin.

**29.6 Identity: the take changes the game, the probe says why [L, 2026-12-14 01:42-01:44 EST, workstation,
headless, desk 0136 SLOT (`--plain`) START #43364, `ident.sh`, `ident-cmp.log`, `probe-stats.log`].** A copy of the
Release-5.5 reference save HUGE_0350 (SHA-256 `87fbdfec...`, a project save) played 350 -> 358 by `run_server.py --load
--save-out end` with VP 5.5.1 data in copies of 0986's pin server bin (server.exe `ee255619...`): the take's fast DLL and
the probe's; the control is 5563's pin run of the same save, server and pin DLL `cfab4443...` (section 28.6). Both exit
0 (46 s each), 0 Lua errors.
- **Probe = pin**: `final-summary.txt` IDENTICAL (`99085b0a...`), `end.body.bin` after the version string IDENTICAL
  (`09101b6f...`, 36,722,002 B). So the probe changes nothing and the pin's eight turns replay exactly (the third time:
  5562, 5563, 5580). `end.pregame.bin` differs from 5563's in 4 bytes only: the loaded save's own path, which holds the
  ticket number (`...\5563\saves\5563-...` against `5580`); the take's and the probe's pregame are identical to each other.
- **Take differs from the pin**: `end.body.bin` after the version string `d1fd897e...` 36,735,158 B (13,156 B more);
  `final-summary.txt` differs for three majors at turn 358: Egypt gold 2299 -> 2353 and units 65 -> 66, America gold
  3924 -> 3868, units 112 -> 111, score 1866 -> 1860, Venice gold 1363 -> 1317, units 37 -> 40, pop 189 -> 190, score
  1185 -> 1190; every other player's line, the cities, the techs and the alive set are equal.
- **Why [L, probe rows]**: 12,242 calls of the setter in the eight turns (1,000 to 1,800 on each full turn 350-357: a player's path cache
  is rebuilt several times a turn, after each invalidation), all on the game-core thread but 138 on the other thread
  (turns 351, 353, 356). 4,085 of them (33 %) brought a value that differs from the one the pin keeps, from the load turn
  on: 130 already on turn 350 (the cache is rebuilt again within the first turn), up to 879 on turn 357; 114 of the 192
  city-domain pairs went stale at least once (32 of them on turn 350). Most changes are small (median 1 %), but 18 rows
  were off by more than a factor 2: e.g. city 524292's sea route stored 48 at the load (no sea route then: the fallback
  `iMaxRange`) and 3,801 from turn 355 on. So from turn 350 the pin computes route gold from values the take has
  replaced; the only code difference between the two DLLs is the one line, so every difference in the take's game is
  the route-gold fix and what the AI did with the changed gold (purchases, units). [I for the chain from route gold to
  units and score; the line-level cause is C.]
- **An upstream detail seen in the probe, not part of #13866 [C, the x64 pin's `UpdateFurthestPossibleTradeRoute`]**: when a
  city has no candidate route the setter stores `iMaxRange`, the range in plots (32 to 93 in this game), while route
  lengths are in normalized units (`SPath::getNormalizedDistanceBase()` times plots; 2,076 to 8,301 here, median 4,206). And the
  candidates are taken with `bIgnoreExisting = false`, so a destination this city already trades with is left out. A
  route measured against the plot fallback gets `100 * length / 48` far above 100, so no distance cut at all [I: from the
  formula]. Before the fix such a fallback stayed for the whole session once stored at the load; after it, it stands
  only on turns with no other candidate. Not changed here; worth a look by whoever next reads the trade code upstream.

**29.7 For the next pin change, and what is not verified.** The next VP 5.5.1 pin change takes `6c2503a7e` (x64) and
`3a2d77011` (i0); when a pin moves onto an upstream base that holds #13866's merged commit, drop the take. No `#line`,
no saved field, no package, no option (a multiplayer fix must be the same on every machine). Not verified: the
multiplayer rejoin itself (HOLD #39025: no multiplayer games); D24 of the take (not part of this ticket's acceptance;
the beta 9 pin batch's D24 covers it if the take joins the batch). The take's game was not played against a hand-computed route gold (the
probe shows the stale values, not the gold of each route); the i0 take was only built (debug), not run.

## 30. #13871 (the travel-time map to the closest city rebuilt every turn) on beta 9's VP 5.5.1 x64 pin, and the shared measurement plan of 5583, 5585 and 5587 (ticket 5583, 2026-12-14)

Upstream VoxPopuliTeam/Vox-Populi #13871 (JohnsterID, trusted list D358), "Refresh the travel times to the closest city
every turn": one commit `8576f5bd2a87c8fcf0cd9923df35c7d23d5832b1` on upstream `1301e9ec5`, `CvGame.cpp` +3,
`git patch-id --stable` `e6fdfe64`. **Still open when taken** (2026-12-14 02:3x EST): the take is the PR head's commit.
Tickets 5585 (#13872, section 31) and 5587 (#13873, section 32) share this section's plan: one pin build, one baseline
series, one identity SLOT. Evidence and scripts: `server/evidence/5583/` (5580's and 5513's forms; README there).
Work folder `C:/c5-64bit-work/5583` (own fork clone, trees, builds, runs; not committed).

**30.1 What it changes [C, the x64 pin 4035ac846 and the PR].** `CvGame::doTurn` gets
`m_cityDistancePathLength.SetDirty()` after `PublishNewGameTurn`. `m_cityDistancePathLength` (`CvDistanceMapByPathLength`,
`CvDistanceMap.cpp`) holds, for every plot, the travel time in turns (path length, `PT_ARMY_MIXED`, at most 36 turns,
72 = very far) to the closest city of each major, of all majors and of all players, with that city's owner and id. It
is rebuilt lazily (`Update` at the next `GetDistance` / `GetFeatureId` / `GetFeatureOwner` while dirty). On the pin it
is made dirty only by `SetClosestCityMapDirty` (game init, a city founded or lost: `CvCity.cpp` 853, `CvPlayer.cpp`
2945, 42225, 46548, `CvPlayerAI.cpp` 3834) and is not saved, so a load rebuilds it from the current roads and features
while a game that kept playing keeps an older map; that is the save/load difference the PR names. `Update` runs one
step-finder reach (`GC.GetStepFinder().GetPlotsInReach`, 36 turns, no player: through unrevealed and foreign plots)
from every city of every living player, barbarians included. With the take this happens once per turn (at the first
reader after `doTurn`) instead of only after a city change. Readers: `CvGame::GetClosestCityDistancePathLength` and
`GetClosestCityByPathLength` (by player, or all / major players), called from 27 sites in CvAIOperation, CvDealAI,
CvDiplomacyAI, CvEconomicAI, CvHomelandAI, CvMilitaryAI, CvMinorCivAI, CvPlayer, CvSiteEvaluationClasses and
CvTacticalAI. The plot-count map
`m_cityDistancePlots` is not touched by the PR (it does not depend on routes). VP64's
`VP64IsClosestCityPlotsMapDirty` (CvGame.h 810, read in `CvPlayerAI.cpp` 3840-3858) reads only the plot-count map, so
the take does not change VP64's code paths.

**30.2 Save format (D239) [C].** `m_cityDistancePathLength` is not serialized (no `CvGame` Read/Write visits it); the
take adds no field. Not for 5574.

**30.3 Branch [C, `pick.sh`, `pick.log`].** Own `--shared` clone `C:/c5-64bit-work/5583/fork` (`mkfork.sh`, handle
identity, D329). `git cherry-pick` of `8576f5bd2` without `-x` onto the x64 pin `4035ac846`: author JohnsterID and the
author date kept, committer the handle, no cherry-pick line (D95); clean. CvGame.cpp has no `#line` lines, so nothing to
renumber; the changed lines are upstream's byte for byte; the patch id (`1f0e4beb`) differs from upstream's only by the
hunk's context (the pin's `doTurn` differs around the line). No i0 branch (the brief: an i0 build only for 5587); no
5.4.8 branch (an AI behaviour change, not a crash or a per-turn desync: D398-D405).

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13871-x64-551` | beta 9's VP 5.5.1 x64 pin `4035ac846` (`deps/dll.lock`, x64-0.1b10-pins) | `bd9234e05f19753956939308371266720213fb7d` (pushed 2026-12-14 16:14 EST after the GAP builds and `privacy.sh`, `push.log`) |

**30.4 The shared measurement plan (5583, 5585, 5587).** All on the workstation through desk 0136 and on oldpc through
MC-B's per-job grant; PENDING (MC desk order #43395 places the GAP, LTO and SLOT after W13's RULE A 5554).
- Trees: `src-base` (the pin, detached), `src-t71`, `src-t72`, `src-t73` (the three take heads), `src-i73` (#13873 on
  the i0 pin), and the counting trees `src-cbase` / `src-c72` (the pin / #13872's take with `count_patch_5585.py`: 0986's
  `TS_*` counters in `FindAndExecuteBestUnitAssignments` and `MN_*` counters in `makeNextAssignments`; the same 20 added
  lines in both, `count_trees.log`).
- GAP (`slot.sh GAP`, `build.sh`): x64 fast `--shorten` of the three heads (fast71/72/73), counting builds cbase and c72
  (fast, `-DVP64_SPEED_P3_COUNT`), i0 debug of src-i73, x64 debug pairs dbg73 and dbgbase (`build_all.py --config debug`
  + `build_server.py --config debug --no-proxy`).
- LTO (`slot.sh LTO`): release-pgo of base, t71, t72, t73 with the pin's own profile `vp64-4035ac846` (`c76009b5...`),
  `--profile-unlocked`.
- SLOT (`slot.sh SLOT ... t71 t72 t73 dbg73 dbgbase`, `ident.sh`): each take's fast DLL in a copy of 0986's pin server
  bin (server.exe `ee255619`), a copy of HUGE_0350 350 -> 358, compared with 5563's pin run (fast pin DLL `cfab4443`,
  final-summary `99085b0a`, copied to the work folder by hash; the control 5580 used); the debug pairs 350 -> 360.
- oldpc (`tb5583.py`, `job5583.py --mode all`): grade A, four arms base, t71, t72, t73 (release-pgo), 12 interleaved
  rounds with rotation per window, G = `VP55-HUGE_0350-B` timed 351..358 and L = `HI-0771-LC21B55-T200` timed 201..210
  (Large, 21 majors: the late stress window on VP 5.5; no 5.5 save of D157's stress map exists, section
  `upstream-13776-scripting-uids.md` 12.2), AI logging off, statistics logging on; statscmp of round 1 of each take
  against base; six sampled profiles (G and L of base, t71, t73); the counting builds once per window.

**30.5 What the two other picks change, read before the runs (for 5585 and 5587; their results go into sections 31 and
32) [C, the PR heads and the x64 pin].**
- **#13872** (CIVITAS-John, `c8977783c5dbabc7ca39e3aec16734ed4ad1ef64` on `1301e9ec5`, CvTacticalAI.cpp +2 -1, patch id
  `dcdf4326`): in `CvTacticalPosition::makeNextAssignments` the candidate loop ran over the first
  `iMaxCandidates = max(5 * iMaxBranches, nChoices / 2)` of the sorted choices; now it goes on past them while
  `gMovesToAdd` is still empty, until one move is added or the choices end. So a position whose whole shortlist was
  blocked (`blocks > 1`, or one blocker with no swap or chain, or only `A_MOVE_DOUBLE`) now gets children instead of
  none. Only positions with an empty shortlist change; the others run exactly as before. On the x64 pin the pick is
  clean (line 10287 area); 15 `#line` lines after it move by one (the numbers-only commit `530424d44`; the check passes
  at the head). Save format unchanged: no saved field. Take branch (pushed, 30.6) `take/upstream-13872-x64-551` `530424d44`.
- **#13873** (CIVITAS-John, `b00c364958b1e97950f2de52302780cccad71b44` on `1301e9ec5`, +52 -13 over CvDangerPlots.cpp/.h,
  CvPlayer.cpp/.h, CvTacticalAI.cpp/.h, CvUnit.cpp/.h, patch id `b5df6f7f`): `CDangerCache` (the tactical search's danger
  cache, `gTactPosStorage`, one global, cleared in `CvTactPosStorage::reset` at every search start, CvTacticalAI.cpp
  14079 at the pin + the pick) gets a direct-mapped table of 8,192 `DamageEntry` (attacker, defender, plot pointers;
  attacker damage, defender damage, damage dealt, damage received), made on first use and refilled with zeros at each
  search's first lookup (`clear()` keeps the capacity; `resize` writes 8,192 entries). `GetUnitDangerForPlot` passes it
  through `CvUnit::GetDanger` -> `CvPlayer::GetPlotDanger` -> `CvDangerPlots::GetDanger` ->
  `CvDangerPlotContents::GetDanger`, where each attacker's `GetSimulatedDamageFromAttackOnUnit` is answered from the
  table when attacker, defender, plot and both damages match (the attack origin `pFrom` is not in the key: on a fixed
  board it follows from attacker and plot). Size: 28 B x 8,192 = 224 KiB in the 32-bit DLL (upstream's figure); in the
  x64 DLL 3 pointers (24 B) + 4 ints (16 B) = **40 B x 8,192 = 320 KiB** [C: the struct, no padding at 8-byte
  alignment], one table per process, kept for the session, plus a 320 KiB zero fill per tactical search. The VP64
  packages on the path do not bypass it: `VP64_SPEED_DANGER`/`DG7` change how the danger plots are filled
  (`UpdateDangerSingleUnit`), not `CvDangerPlotContents::GetDanger`'s attacker loop; `VP64_SPEED_P3`'s
  `CvTactPosStorage::reset` keeps calling `dangerCache.clear()` (VP64's kept-bytes rule MB2 does not count the new
  vector) [C, src-t73]. x64 pick clean; `#line`: CvTacticalAI.cpp and .h numbers-only commit `54c901906` (check passes
  at the head); CvUnit.cpp's one `#line` (4823, after a `VP64_SPEED_P5` block) follows the file's physical numbering and
  fails the stripped-file check at the pin already, and the pick changes one line in place after it, so it is left as
  the pin has it. i0 pick clean (no `#line` lines there). Save format unchanged. Take branches (pushed, 30.6)
  `take/upstream-13873-x64-551` `54c901906`, `take/upstream-13873-i0-551` `7b5004342`.

**30.6 The plan's GAP builds [L, 2026-12-14 15:56-16:14 EST, workstation, one plain GAP on desk 0136 (START #43575, order #43534),
each through quietlock run, `build.sh`, `builds.txt`, `gap.log`].** No LTO, functional only, never timed. All exit 0:

| Kind | Tree | Command | Result |
|---|---|---|---|
| fast71 / fast72 / fast73 | take heads `bd9234e05` / `530424d44` / `54c901906` | `build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs | 0 errors, 0 unresolved, narrowing 796 (baseline 809, **0 new**) each; DLLs `31a2a7e1...` / `4e6b4710...` / `5a26824d...`; 111-116 s |
| cbase / c72 | the pin / #13872's take + `count_patch_5585.py` | the same without `--shorten`, `CL=-DVP64_SPEED_P3_COUNT` | `6f53a450...` / `1b9f7b0c...`; 102-107 s |
| i73 | `take/upstream-13873-i0-551` `7b5004342` | the tree's `build_vp_clang.py --config debug` (`server/evidence/0902/build_x86.sh`) | `39e7e362...`; 60 s |
| dbg73 / dbgbase | #13873's take / the pin | `build_all.py --config debug --offline --unlocked` + `server/build_server.py --config debug --no-proxy --unlocked` (VPDEBUG, own debug stubs; the server program is `VP64Server.exe`) | 0 errors, 0 unresolved, narrowing 796 / 0 new; DLLs `fef8352a...` / `0bd1139e...`; 225 s / 166 s |

All four take branches were pushed to VP64 as new branches after these builds and `privacy.sh` (fork_identity check
and the grep) passed (`push.log`, 16:14 EST): `take/upstream-13871-x64-551` `bd9234e05`, `take/upstream-13872-x64-551`
`530424d44`, `take/upstream-13873-x64-551` `54c901906`, `take/upstream-13873-i0-551` `7b5004342`.

**30.7 Identity of the three takes on HUGE_0350 [L, 2026-12-14 16:34-16:37 EST, workstation, headless, desk 0136 SLOT
(`--plain`) START #43590, `ident.sh`, `ident-cmp.log`].** A copy of the Release-5.5 reference save HUGE_0350 (SHA-256
`87fbdfec...`, a project save) played 350 -> 358 by `run_server.py --load --save-out end`, VP 5.5.1 data, each take's
fast DLL in a copy of 0986's pin server bin (server.exe `ee255619`); the control is 5563's pin run (fast pin DLL
`cfab4443`, the same save and server; copied by hash into the work folder), as in 29.6. All exit 0 (45-48 s), 0 Lua
errors; `CvAssert.log` holds the pin's two stock asserts (CvGame.cpp 6101 and 6195, diplomacy responses) and nothing
else in every arm. `end.pregame.bin` differs from the pin run's in 2 bytes only, the loaded copy's own path (`5563`
against `5583`); the three takes' pregame bytes are identical to each other.

| Arm | `final-summary.txt` | `end.body.bin` after the version string (36,722,002 B) | Reading |
|---|---|---|---|
| t71 (#13871) | IDENTICAL `99085b0a` | **IDENTICAL** `09101b6f` | the rebuilt travel-time map changed no decision in these 8 turns: here #13871 is a cost only |
| t72 (#13872) | IDENTICAL | **DIFFERS** (`4dc3a113`, same length) | the extended candidate loop changed tactical moves; no player-level total moved by turn 358 |
| t73 (#13873) | IDENTICAL | **IDENTICAL** `09101b6f` | upstream's "byte-identical decisions" holds here (5587; the release-pgo statscmp is in 32) |

**30.8 Turn time, grade A [L, oldpc, job `20261214-163748-6cec`, 2026-12-14 16:40-17:21 EST, MC-B's grant #43569;
evidence `server/evidence/5583/oldpc-6cec/`].** One quiet job, all four arms release-pgo with the pin's own profile
`vp64-4035ac846` (PGO unmatched: base 0, t71 0, t72 1, t73 9 of 30,170 functions, `lto.log`), server.exe `ee255619`, VP 5.5.1
test data (5381's `testdata551`), AI logging off, statistics logging on; 12 rounds of the four arms interleaved, the
order rotated each round, one process at a time; seconds per AI turn = the mean of server.exe's `turn-times.tsv` over
the timed turns (boot and load excluded: G 5.2-5.4 s, L 3.5-3.6 s in every arm). `perf/tbjobs/analyze.py --ref base`
(`analyze-G.txt`, `analyze-L.txt`). The job ran alone (`alone` true, foreign cores 0.113, `disturbed_by` empty, no
`refused` line); `windowcheck.py` flagged 5 windows (MsMpEng.exe at about 0.14 core; one 16:48-16:50 window at 1.05
cores), and every verdict below is the same with the flagged runs left out (`windowcheck-series-*.txt`). oldpc's free
commit before the submit: 6.05 GB (memprobe `20261214-163636-4690`; floor 6 GB).

| Window | base s/turn (sd, cv) | t71 = #13871 | t72 = #13872 | t73 = #13873 |
|---|---|---|---|---|
| G `VP55-HUGE_0350-B` 351-358 | 2.641 (0.032, 1.22 %) | 2.721: **+0.079 s, +3.00 % (95 % CI +0.046 .. +0.112 s)**, significant; flagged out +2.81 % (+1.35 .. +4.27 %) | 2.669: +1.03 % (CI -0.71 .. +2.77 %), not significant | 2.647: +0.21 % (CI -1.21 .. +1.63 %), not significant |
| L `HI-0771-LC21B55-T200` 201-210 | 1.560 (0.014, 0.92 %) | 1.616: **+0.057 s, +3.63 % (CI +0.045 .. +0.068 s)**, significant; flagged out +3.55 % (+2.70 .. +4.41 %) | 1.573: +0.84 % (CI -0.07 .. +1.74 %), not significant; flagged out -0.05 % | 1.557: -0.15 % (CI -1.07 .. +0.77 %), not significant |

Smallest detectable differences: G 0.044-0.060 s, L 0.016-0.019 s. The games (statscmp of round 1's stats.db against
base, every table): **t71** G IDENTICAL (15 tables, 102,433 rows), L DIFFERENT from turn 204 (only `WorldStateLog`: one
city-state's approach counters, `MinorIgnore` 297 -> 296 and `MinorProtective` 83 -> 84, i.e. one minor's approach
to one major changed; the minor-civ AI reads `GetClosestCityByPathLength` / `GetCityDistancePathLength`, CvMinorCivAI.cpp
3026 and 9184 [I: the reader that changed]); **t72** G DIFFERENT from turn 357 (`MapUnitsState`: 10 unit positions,
one unit's HP at 359; `MilitarySummary` danger at 358), L IDENTICAL; **t73** IDENTICAL in both windows.

**Why #13871 costs about 3 % [L, one sampled profile per window and arm, `perf/sampler` 10 ms; `delta-G-t71.txt`,
`delta-L-t71.txt`, inline-aware shares `share.txt`].** `CvDistanceMapByPathLength::Update` (inclusive) takes 0.65 G
cycles on the pin in G (1.6 %) and 0.18 G in L (0.3 %): the one rebuild after the load (no city changed hands in these
turns). With the take it takes **1.80 G (4.3 %) in G and 1.85 G (3.3 %) in L**: one rebuild per turn, a 36-turn
step-finder reach from every city (`GetPlotsInReach`). The increase, +1.15 G (2.9 % of base's 40.3 G) and +1.67 G (3.0 %
of 54.9 G), matches the timed +3.0 % / +3.6 % (the profile totals: +3.7 % G, +0.8 % L, one run each and noisy). The cost is per city and per reach, so it grows with the number of cities and the map size:
upstream's 0.16-0.20 s per turn on a Huge map at T150 with 176 cities is their machine and save; here it is 0.08 s on
the huge late save and 0.06 s on the Large one, on oldpc.

**30.9 Recommendation for 5583 (the MC's decision; acceptance: "otherwise ask the MC with the numbers").** The cost is
not within noise and not small: +3.0 % (huge, T351-358) and +3.6 % (Large, T201-210) of every AI turn, for a fix whose
game effect in these 18 turns was one city-state's approach (L) and nothing on the huge save. For comparison, 5513's six
tactical fixes together made the turn 1.0-1.6 % faster. So **not into beta 9's pin batch as it is**; the take branch
stays on VP64 for a later decision. Options for the MC: (a) take it as is (save/load and hot-join consistency of the
travel-time map, at +3 %); (b) a cheaper refresh of the same map, e.g. only when a route or feature changed since the
last rebuild (`CvPlot::setRouteType`, `setFeatureType`, pillage), or every N turns, which keeps all machines in step
because every machine plays the same turn processing; whether (b) saves much in a late game, where some road changes
somewhere almost every turn, is not measured [I]; upstream only if asked (D344); (c) leave it out. The save/load
difference the PR fixes stays in the pin meanwhile: a loaded game rebuilds the map from the current roads and features,
a game that kept playing uses the map of its last city change (30.1).

## 31. #13872 (the tactical search looks past a blocked shortlist) on beta 9's VP 5.5.1 x64 pin (ticket 5585, 2026-12-14)

Upstream VoxPopuliTeam/Vox-Populi #13872 (CIVITAS-John, trusted list D358), "Keep looking when every shortlisted
tactical move is blocked": one commit `c8977783c5dbabc7ca39e3aec16734ed4ad1ef64` on upstream `1301e9ec5`,
CvTacticalAI.cpp +2 -1, patch id `dcdf4326`. **Still open when taken.** What it changes: 30.5. Measured in 5583's shared
plan (30.4, 30.6-30.8); acceptance `server/evidence/5585/acceptance.txt`; raw evidence `server/evidence/5583/`.

**31.1 Branch and builds [C, L].** `take/upstream-13872-x64-551` `530424d44573e75d5a2c8c7a4c2e6d45a399893a` on the x64
pin `4035ac846` (pushed 2026-12-14 16:14 EST): the PR's commit (author John Chen and the author date kept, no
cherry-pick line, changed lines = upstream's; patch id `8bf0355b` by context only) + the numbers-only `#line` commit (15
`#line` lines after line 10287 move by one; the check passes at the head). Fast `--shorten` exit 0 (narrowing 796 / 0
new, `4e6b4710...`), release-pgo with the pin's profile exit 0 (1 of 30,170 functions unmatched, `7f11abf0...`).
Save format unchanged (a loop bound; no saved field). No 5.4.8 branch (AI behaviour, D398-D405).

**31.2 Turn time [L, 30.8's job].** G (huge 351-358) 2.641 -> 2.669 s: **+1.03 % (95 % CI -0.71 .. +2.77 %), not
significant** (flagged windows out +0.74 %); L (Large 201-210) 1.560 -> 1.573 s: **+0.84 % (CI -0.07 .. +1.74 %), not
significant** (flagged out -0.05 %). Detectable 0.060 s (G), 0.019 s (L). The work the change adds is small: the
counting runs (31.3) make G 140,443 -> 140,677 position expansions (+0.17 %) and L 206,275 -> 206,379 (+0.05 %), so a
cost of the order of the point estimates is not expected from the change itself [I].

**31.3 Behaviour sign [L, the counting builds cbase / c72 of 30.4 played once per window in the same job;
`count-G/`, `count-L/` of `server/evidence/5583/oldpc-6cec/`].** `MN_*` counters of `count_patch_5585.py` in
`makeNextAssignments`, cumulative to the last turn counted (G 357, L 210):

| Counter | G pin | G take | L pin | L take |
|---|---|---|---|---|
| position expansions (`MN_CALL`) | 140,443 | 140,677 | 206,275 | 206,379 |
| ... with no move to add, so no child (`MN_EMPTY`) | 136 | **3** | 30 | **12** |
| ... of them with choices left past the shortlist (`MN_SHORTBLK`) | 133 | 0 | 18 | 0 |
| candidate loops that went past the shortlist (`MN_BEYOND`) | 0 | 147 | 0 | 18 |

So on the pin 133 (G) and 18 (L) expansions ended without a child although moves remained beyond the shortlist; with
the take every one of them found a move (no `MN_SHORTBLK` left), and childless expansions fell from 136 to 3 and 30 to
12. 0986's `TS_*` counts (calls 542 / 1,465, searches 591 / 1,640, plans executed 420 / 1,055, failed executions 43 /
159) are equal in both arms to the last turn counted: the extra children changed which plan was chosen, not how many
searches ran. Upstream's crowded replayed turn (finished plans 0 -> 625) is an extreme case; in these two late windows
the case is rare (about 0.1 % of expansions on G, under 0.01 % on L).

**31.4 Games [L].** The take changes decisions on purpose. HUGE_0350 350 -> 358 (30.7): final-summary IDENTICAL, body
DIFFERS. statscmp of the series' round 1: G DIFFERENT from turn 357 (`MapUnitsState`: 10 unit positions and one unit's
HP; `MilitarySummary`: one danger value at 358), L IDENTICAL over 71,492 rows.

**31.5 Recommendation.** Neutral on time within what the series can resolve, with a clear behaviour sign (no tactical
position is left without a move while moves remain): **take with the next pin batch** (D358). Not verified: D24 of the
take (the batch's D24 covers it), that the AI plays better (only that it now acts where it found nothing), other saves
and phases of the game.

## 32. #13873 (damage forecasts reused within a tactical search) on beta 9's VP 5.5.1 x64 pin (ticket 5587, 2026-12-14)

Upstream VoxPopuliTeam/Vox-Populi #13873 (CIVITAS-John, trusted list D358), "Reuse pairwise damage forecasts within a
tactical search": one commit `b00c364958b1e97950f2de52302780cccad71b44` on upstream `1301e9ec5`, +52 -13 over eight files,
patch id `b5df6f7f`; upstream compiled it only for the 32-bit DLL and ran no debug build. **Still open when taken.** What
it changes and the table's size: 30.5. Measured in 5583's shared plan (30.4, 30.6-30.8); acceptance
`server/evidence/5587/acceptance.txt`; raw evidence `server/evidence/5583/`.

**32.1 Branches and builds [C, L].** `take/upstream-13873-x64-551` `54c90190680c8f5fc7afbbb3f5c833f7059bcf71` on the x64
pin `4035ac846` (the PR's commit, author John Chen and the author date kept, no cherry-pick line, changed lines =
upstream's; + the numbers-only `#line` commit for CvTacticalAI.cpp/.h) and `take/upstream-13873-i0-551`
`7b50043424c065f1e718012edfd1fe98d1486f96` on the i0 pin `24c74daf6`; both pushed 2026-12-14 16:14 EST. All builds exit 0
(30.6): x64 fast `--shorten` (narrowing 0 new), i0 debug, the x64 debug pair (VPDEBUG, `build_all` + `build_server`), and
release-pgo with the pin's profile (9 of 30,170 functions unmatched: the changed danger and tactical functions). Save
format unchanged (the table is a member of the tactical storage, never saved). No 5.4.8 branch.

**32.2 Identity: exact [L].** Every comparison is equal, as upstream claims:
- HUGE_0350 350 -> 358, fast DLL, against 5563's pin run (30.7): final-summary and the body after the version string
  IDENTICAL.
- The release-pgo arms in the oldpc series: statscmp of round 1 against the pin, G IDENTICAL (15 tables, 102,433 rows,
  turns 350-359) and L IDENTICAL (16 tables, 71,492 rows, turns 200-211).
- The x64 debug pairs 350 -> 360: the take's final-summary and body equal the pin's debug build's.
The table's key compares the attacker, defender and plot pointers and both damages, and the search's board is fixed,
so a hit returns what `GetSimulatedDamageFromAttackOnUnit` would; a hash collision only replaces an entry [C].

**32.3 Turn time [L, 30.8's job].** G (huge 351-358) 2.641 -> 2.647 s: **+0.21 % (95 % CI -1.21 .. +1.63 %), not
significant** (flagged out -0.21 %); L (Large 201-210, the late stress window on 5.5) 1.560 -> 1.557 s: **-0.15 % (CI -1.07
.. +0.77 %), not significant**. Detectable 0.049 s (G), 0.019 s (L). One sampled profile per window and arm
(inline-aware `share.txt`): the forecasts themselves fall (`GetSimulatedDamageFromAttackOnUnit` G 0.48 -> 0.22 G cycles,
L 0.46 -> 0.42), the cache costs time of its own (`CDangerCache::` G 0.04 -> 0.42 G, L 0.52 -> 0.36 G, which includes the
existing danger map's lookups), and the unit-assignment search's share moves within one profile's noise (G 8.3 -> 7.9 %,
L 16.7 -> 16.4 %). Upstream's -8.6 % of search time over 1,011 searches (T429-488 of their game) would be about -0.7 % of
a G turn and -1.4 % of an L turn if the search shares were the same; the series does not see it, and the cache's own
cost (a 320 KiB zero fill at each search's first lookup: up to 591 searches in G and 1,640 in L, about 0.19 GB and 0.5 GB
written over the windows [I: from the counts]) is a likely part of why.

**32.4 Memory [C, L].** 8,192 entries x 40 B = **320 KiB** in the x64 DLL (224 KiB in the 32-bit one), one table per
process (the tactical search runs on the game-core thread only), made on first use and kept; the peak working set of the
server is equal in both arms (G 216 MB, L 188-189 MB: under the series' resolution).

**32.5 Debug run of 10 turns: no assert from the change [L, 2026-12-14 16:37-16:44 EST, SLOT START #43590].** The x64
debug pair of the take (`dbg73`, VPDEBUG DLL `fef8352a...`, `VP64Server.exe`) and of the pin (`dbgbase`, `0bd1139e...`)
played a HUGE_0350 copy 350 -> 360 (203 s and 201 s, exit 0, 0 Lua errors): each `CvAssert.log` holds the same two stock
asserts (CvGame.cpp 6101 "Failed to generate diplo response query" and 6195, LEADER_WASHINGTON), and the two games are
identical. The i0 debug DLL was built, not run.

**32.6 Recommendation.** Identical in every comparison and not slower: **take with the next pin batch** (D358). The
speedup upstream measured is not visible in a whole AI turn here, so no speed claim is made for it (no
`research/08-performance` row). Not verified: D24 of the take (the batch's D24 covers it), other saves and phases.

## 33. Beta 9's DLL pin batch 2: #13866, #13872 and #13873 on new VP 5.5.1 pins (ticket 5595, 2026-12-14)

Evidence and scripts: `perf/evidence/5595/` (runbook, the 5595 paragraph; 5562's form, section 27). Fork VoxPopuliTeam/VP64,
own `--shared` clone `C:/c5-64bit-work/5595/fork` (handle identity, remote `vp64`). The batch takes the three take branches
accepted after 5562's pins (5580 section 29, 5585 section 31, 5587 section 32); #13871 (5583, section 30) is not in it
(30.9, the MC's decision (c)). Not for the 5.4.8 line: none of the three is a crash fix (D410; 29.3).

**33.1 The branches [C, `branch.log`, `verify.log`, `privacy.log`, 2026-12-14 17:52-17:58 EST].** `git cherry-pick --ff`
of each take branch's own commits over the pin, in this order; no -x (D95), author and author date kept, committer the
handle (`branch_5595.sh`).

| Branch (new) | Base | Commits | Head |
|---|---|---|---|
| `take/upstream-13872-i0-551` | i0 pin `24c74daf6` | upstream #13872's PR commit `c8977783c` (the same commit `take/upstream-13872-x64-551` carries as `c6dddb6cb`; author John Chen kept, no cherry-pick line); patch id `dcdf4326` = upstream's (on x64 it differs by context only, `8bf0355b`); the i0 pin has no `#line` lines, so no numbers commit | `8ce7e8b2ccdd88b27f5f83067842ee876dd279a7` |
| `x64-0.1b9b-pins` | x64-0.1b10-pins `4035ac846` | 5580 `6c2503a7e` (as is) + 5585 (PR commit + `#line` commit, patch ids equal to the take's) + 5587 (PR commit, patch id equal; `#line` commit remade, below) = 5 | `ee108267958c723e3fa31bfa7c1922a6170b698c` (Release-5.5-167-gee10826795, fingerprint `ffdac6a2...` 508 files) |
| `i0-0.1b9b-pins` | i0-0.1b10-pins `24c74daf6` | 5580 `3a2d77011` (as is) + the new i0 take of #13872 + 5587 `7b5004342` = 3, every patch id equal to its source's | `5fa48f5aafef4ee63cd0a795f05a135b50d47fad` (Release-5.5-117-g5fa48f5aa, fingerprint `d99eb125...` 486 files) |

**The one conflict: two numbers commits in one file.** 5585's and 5587's take branches each carry a numbers-only commit
("VP64 packages: #line numbers after the upstream pick") that renumbers the `#line` lines of CvTacticalAI.cpp (and
5587's also CvTacticalAI.h) after its own PR commit, each made on the pin alone. Over 5585's numbers, 5587's
`54c901906` conflicts in CvTacticalAI.cpp (the same `#line` lines, 5585 having moved those after line 10287 by one).
Resolved in the take's own form: the pick aborted and the commit made again by `perf/evidence/0986/line_check_0986.py
--fix` on the files 5587's PR commit changed whose `#line` lines pass the check at the pin (CvUnit.cpp's one `#line`
fails at the pin already and stays as the pin has it, 30.5), committed with `commit -C 54c901906` (message and author
kept): 34 `#line` lines changed in the same two files as the source (CvTacticalAI.cpp 24 + 8 already right, .h 10),
patch id `cee04166` against the source's `2b84169b`. Checks (`verify_5595.sh`): the full merge-tree chain of the three
take heads conflicts for the same reason, so the head is compared with a merge-tree chain of the takes' PR commits
(numbers commits left out): they differ in `#line N` lines only (34 lines, 0 other changed lines); `line_check_0986.py`
at the head OK in CvTacticalAI.cpp, CvTacticalAI.h, CvTradeClasses.cpp and CvUnit.h, CvUnit.cpp failing exactly as at the
pin; the i0 head's tree equals the merge-tree chain of its three sources. A later batch that meets two numbers commits in
one file does the same: never pick the second numbers commit over the first; regenerate.

Upstream status when taken (2026-12-14 17:5x EST): #13872's PR head is still `c8977783c` (unchanged since 5585);
#13866 and #13873 as in 29 and 32 (open; their merged commits' patch ids are compared when upstream merges).

**33.2 What the pin feeds [C/L, 2026-12-14].** (a) `deps/dll.lock`, `deps/i0.lock`: moved in the batch's last commit.
(b) Purity (`purity_5595.sh`, `purity.log`): derive at the head 170 kept, 0 dropped; `AUDITED_AT` moved to `ee1082679`;
re-baselined, `cmp_baselines` 170 identical, 0 with moved lines (no audited function's file moved: the three takes touch
CvTradeClasses, CvTacticalAI, CvDangerPlots, CvPlayer and CvUnit away from every cited line); `gen_pure_list --check` OK;
`test_purity_drops` 19 passed (5.5), 18 + 1 skipped (5.4.8). (c) The i0 `-ia` instruments patch: `ia-24c74daf6.patch`
applies unchanged on `5fa48f5aa` (`iapatch.py` 1 of 1, 26 files; no hunk touches the three takes' lines); copied as
`tools/release/ia/ia-5fa48f5aa.patch` (the same bytes, SHA-256 `16aab7c0...`) with its README row (`iapatch.log`: the pick
by pin, 1 of 1). Before the copy, `iapatch.py --commit 5fa48f5aa...` without `--patch` fell back to the by-base row (0766's
`ia-b0bce8c2f-0766.patch`), which fails seven hunks on this pin: a new i0 pin always needs its own `ia-<pin>.patch` file.
(d) `proxy/model` (`regen_model --write`, `model-report.txt`): EQUAL; only time, source path, commit and the AST counts
moved (none of the three takes touches a Lua binding file or a proxy-modelled interface). (e) The DB import coverage test
on the head's fast DLL: 3 passed. (f) `test_pin_defaults` 6 passed once the i0 `release` line names `i0ship-5fa48f5a`.
(g) Turn-time baselines: none on this pin (5580 and 5585 change play; the grade A series of 30.8 measured 5585 and 5587
alone on the old pin, not significant).

**33.3 Builds [L, workstation].** Light builds before the desk places on the MC's word (#43685), 2026-12-14
18:01-18:09 EST, below normal, one at a time through quietlock run, `--jobs 4` (`fast_5595.sh`, `fast.log`): x64 fast of
the head `ee1082679` `4882ddac...` 13,935,616 B (0 errors, 0 unresolved, narrowing 796, baseline 809, **0 new**, 13 gone;
compile 114 s); x64 fast of the identity arm p72 = `1c35aa2aa` (the pin + 5580 + 5585, without 5587) `ca6f3956...`
(0 new); i0 debug of `5fa48f5aa` `13e9eb87...` 19,920,896 B (38 s) and of `take/upstream-13872-i0-551` `8ce7e8b2c`
`6e778d33...` (35 s). LTO place (0136 LTO START #43718, 21:17-21:28 EST; an earlier START #43713 at 21:10 ran no step,
see the trap in the runbook paragraph): pgo-instr of `ee1082679` `93402265...` 31,928,320 B (0 errors, 0 unresolved,
narrowing 796, 0 new; link 308 s); i0 release of `5fa48f5aa` `cb1344de776b2d133f82559dba0ba029c4155614394a103523eff5b4e54e0e8c`
12,165,120 B (link 210 s; PDB `498cfd3a...`; version string "Release-5.5-117-g5fa48f5aaf Clean"), laid out for the MC as
`C:/c5-64bit-work/5595/layouts/i0ship-5fa48f5a` (SHA256.txt, `sha256sum -c` OK) and named by `deps/i0.lock`'s `release`
line.

**33.4 Identity [L, 0136 SLOT START #43728, 2026-12-14 21:29-21:31 EST, workstation, headless `run_server.py --load`,
fast DLLs, VP 5.5.1 data, a copy of the Release-5.5 reference save HUGE_0350 (SHA-256 `87fbdfec...`) 350 -> 358 in copies
of 0986's pin server bin (server.exe `ee255619`); control 5563's pin run of the same save (fast DLL `cfab4443`, summary
`99085b0a`), as 29.6 and 30.7; `ident_5595.sh`, `ident-cmp.log`].** Both arms exit 0 (62-63 s), 0 Lua errors, each
`CvAssert.log` only the pin's two stock asserts (CvGame.cpp 6101, 6195).
- **head (`ee1082679`) = p72 (`1c35aa2aa`, without 5587)**: `final-summary.txt` (`8b940145`), `end.pregame.bin` and the end
  body after its version string (`898f0bee`, 36,735,158 B) byte-identical. So #13873 changes nothing inside the batch, as
  it changed nothing alone (32.2).
- **head against the old pin**: differs, by design. `final-summary.txt` differs in exactly the three lines 5580's take
  alone changed (29.6: Egypt gold 2299 -> 2353, units 65 -> 66; America gold 3924 -> 3868, units 112 -> 111, score
  1866 -> 1860; Venice gold 1363 -> 1317, units 37 -> 40, pop 189 -> 190, score 1185 -> 1190), and the body has 5580's
  length (36,735,158 B, 13,156 B more than the pin's) but not 5580's hash (`d1fd897e` alone, `898f0bee` here): #13872's
  tactical changes (30.7: body differs, no player total moved by 358) ride on top. `end.pregame.bin` differs from the
  control's only by the loaded copy's path (ticket number in the folder name, as 29.6).

**33.5 PGO profile [L, D338 record, the same SLOT #43728, 2026-12-14 21:31-21:33 EST].** Trained on the workstation
in 5595's SLOT on the MC's word (#43685), headless, untimed, by `perf/evidence/5595/train_5595.py` (5562's
train_5562.py; train.py's three runs and merge, its Release-5.5-save check not applied as in 5423 and 5562), copies of the
saves under `C:/c5-64bit-work/5595/train-saves`, VP 5.5.1 data, pgo-instr DLL `93402265...`: G `VP55-HUGE_0350-B`
350->355 41 s, L `HI-0771-LC21B55-T200` 200->210 44 s, S continents-standard fixed seed 0->50 18 s, all passed, 0 Lua
errors (`train.log`). Profile `vp64-ee1082679.profdata` SHA-256
`beb75242484262bdcad4bb1945f54b12dd6911dbe8f07727c0342231cb9d7df3`, 7,434,128 B, 30,173 functions (4035ac846's: 30,170),
LLVM 19.1.7; kept as `<pgo_dir>/vp64-ee1082679.profdata` (`C:/c5-64bit-work/keep/pgo`), named in `deps/dll.lock` and
`tools/x64-dll/pgo/pgo.lock` (`pgo5595.py lock`). The release that ships this pin attaches this file and its hash (D338).
The release-pgo link of `ee1082679` with it (0136 LTO START #43731, 21:34-21:41 EST, plain source copy, fingerprint
matched): DLL `8fa417e9f9ee77e7e9bb2097a2d90e1f80a27ca4a422c133c58d81b2e7f2e43b` 17,238,016 B, 0 errors, 0 unresolved,
narrowing 796 (0 new), unmatched 0 of 30,173 functions (threshold 1 %), every PGO diagnostic 0, link 378 s, peak 9.6 GB
private.

**33.6 D24 [L, workstation, headless, 0136 SLOT, `run_d10.py --games tiny,standard --allow-subset --jobs 1`, 2026-12-14
21:42-22:04 EST].** x64 release-pgo `8fa417e9...` of `ee1082679` in server.exe `ee255619` against the i0 release
`cb1344de...` of `5fa48f5aa`, VP 5.5.1 data: **PASS**, parts 1-3, tiny and standard (1288 s, 0 `refused` lines;
`perf/evidence/5595/d24-551-report.txt`). The huge game was not run (subset, as 5423 and 5562). None of the three takes
adds or changes a saved field (29.2, 30.5, 31.1, 32.1), and this is the batch's save compatibility proof (D239).

**33.7 Pushed and open.** `take/upstream-13872-i0-551` pushed 2026-12-14 18:09 EST after its i0 debug build; the two pin
branches pushed as new branches after D24 and a clean privacy check on the MC's word (#43685; `push.log`). For the MC at
the merge: lay out `C:/c5-64bit-work/5595/layouts/i0ship-5fa48f5a` into `<pins_dir>/dlls/` (named by `deps/i0.lock`'s
`release` line). Not verified: the huge D24; a turn-time baseline on the new pin; the `-ia` DLL of `5fa48f5aa` (the release
take builds it); the i0 debug and release DLLs were built, not played (the D24 played the i0 release).

## 34. #13875 (a support unit keeps its own tile outside the tactical search radius) on the VP 5.5.1 x64 pin ee1082679, and the shared measurement plan of 5598 and 5597 (ticket 5598, 2026-12-15)

Upstream VoxPopuliTeam/Vox-Populi #13875 (CIVITAS-John, trusted list D358), "Let support units stay put outside the
tactical search radius": one commit `46c701d221e32f0743956170f1f6117b90899b64` on upstream `1301e9ec5`, CvTacticalAI.cpp
+3 -4, `git patch-id --stable` `f46f088d`; compiled only upstream (MSVC 2008 and clang-cl x86; a replay on the author's
simulator fork, no in-game build). **Still open when taken** (2026-12-15 00:0x EST): the take is the PR head's commit.
Ticket 5597 (#13874, section 35) shares this section's plan: one pin build, one baseline series, one identity SLOT.
Evidence and scripts: `server/evidence/5598/` (5583's form, README there). Work folder `C:/c5-64bit-work/5598` (own fork
clone, trees, builds, runs; not committed). Not for beta 9 (its cut is 2026-12-15 18:00 EST): the next pin batch.

**34.1 What it changes [C, the x64 pin ee1082679 and the PR].** `CvSupportPosition::updateMovePlotsForUnit` (the support
search inside the tactical search: Great Generals, Great Admirals, siege towers; CvTacticalAI.cpp 12778 at the pin) builds,
on a cache miss, the plots a support unit can reach this turn and drops every plot whose distance to the target is more
than `TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 2` (4 + 2 = 6). On the pin that filter also drops the unit's own plot when
the unit starts farther away, so a General waiting in a safe city 7 or more plots from the fight keeps only plots near
it; when none of those is safe, `AddSupportMoves(..., bEarlyExit = true)`, called for every ending of the tactical search
by a player with a General, Admiral or siege tower in it (`CvTacticalPosition::makeNextAssignments`, 10481), finds no
move for that unit and returns false, so every ending is refused (`giInvalidEndPos`, no problem unit named). With the
take the unit's own plot is never dropped by the distance filter (`it->iPlotIndex != unit.iPlotIndex && ...`); the
safety and end-turn checks after it are unchanged, and the limit for moving to another plot stays. Upstream's replay:
General at distance 9, all 48 kept plots unsafe, 1,424 of 1,424 endings refused before, 577 completed after.
The change acts only through the support search's plot set; a game in which no support unit starts beyond distance 6
of a target is unchanged.

**34.2 Save format (D239) [C].** No saved field: the reachable-plot cache (`gReachablePlotsLookup`) is rebuilt per search.
Not for 5574.

**34.3 Branches [C, `mkfork.log`, `pick.log`, `privacy.log`, `push.log`].** Own `--shared` clone `C:/c5-64bit-work/5598/fork`
(`mkfork.sh`, handle identity, D329). `git cherry-pick` without `-x` of each PR's one commit onto the x64 pin
`ee1082679` (x64-0.1b9b-pins, `deps/dll.lock`): author John Chen and the author date kept, committer the handle, no
cherry-pick line (D95); both clean; patch ids equal to upstream's; changed lines byte for byte upstream's. Each pick
moves `#line` lines of the VP64 package blocks after it, so each branch carries a numbers-only commit
(`perf/evidence/0986/line_check_0986.py --fix`; the check passes at the pin and at each head). Both pushed to VP64 as
new branches 2026-12-15 00:08 EST after the fast builds and `privacy.sh`. No 5.4.8 branch (AI behaviour, not a crash or
a per-turn desync: D398-D405). No i0 branch (no i0 build was asked).

| Branch (new, VP64) | Base | Commits | Head |
|---|---|---|---|
| `take/upstream-13875-x64-551` | x64 pin `ee1082679` | #13875 `aec06b470` (patch id `f46f088d` = upstream's) + `#line` commit (13 lines after line 12814) | `81cbe37933d03ddc1a1801a44bd087d2b1c03bbf` |
| `take/upstream-13874-x64-551` | x64 pin `ee1082679` | #13874 `c48e17502` (patch id `4879c5ca` = upstream's) + `#line` commit (all 32 `#line` lines of the file) | `7510ef3cd5636d1ba5e3802a8ab73467e3293d22` |

The two take branches touch the same file and both carry a numbers-only commit: a batch that takes both regenerates the
second numbers commit (33.1's rule), never picks it over the first.
The pin moved during the work (5599, 2026-12-15: x64-0.1b9c-pins `0ad1ec653` = ee1082679 + #13876's CvGame.cpp part). The
takes stay on ee1082679 as measured (MC 04:4x: rebase only if it costs nothing; it would cost new builds with the new
profile, a new identity control and the count job again). Both take branches merge cleanly onto `0ad1ec653`
(`git merge-tree`, 2026-12-15 04:40 EST; #13876 touches only CvGame.cpp) [C].

**34.4 The shared measurement plan (5598, 5597).**
- Trees: `src-base` (the pin, detached), `src-t75`, `src-t74` (the take heads), and the counting trees `src-cbase`,
  `src-c75`, `src-c74` (`count_patch_5598.py`: 0986's `TS_*` counters in `FindAndExecuteBestUnitAssignments` and, at
  the places the two PRs act, `SU_*` (support search: endings checked and refused, a support unit's own plot beyond
  distance 6 and whether it was kept), `DE_*` (searches, searches that completed no candidate, those after 5,000 or more
  positions = upstream #13874's "dead-end searches", positions in hundreds), `EP_*` (endings refused, with a problem
  unit) and `DD_ELIG` (end-turn checks where #13874's reduced discount applies); the same 45 added lines in all three
  trees, `count_trees.log`).
- Light builds under the OWNER PLAYS hold #43747, below normal, one at a time through quietlock run, `--jobs 4`, no
  desk slot (MC #43756): x64 fast `--shorten` of the two heads (fast75, fast74), counting builds cbase / c75 / c74 (fast,
  `-DVP64_SPEED_P3_COUNT`), x64 debug builds dbgbase / dbg75 / dbg74 (`build_all.py --config debug --offline` +
  `build_server.py --config debug --no-proxy`).
- oldpc count job (MC-B's grant #43757): the three counting DLLs once on G and L (untimed).
- LTO (desk order #43756, after the lift): release-pgo of base, t75, t74 with the pin's own profile `vp64-ee1082679`
  (`beb75242...`), `--profile-unlocked`.
- SLOT: each take's fast DLL in a copy of 5595's server bin (server.exe `ee255619`) on a copy of HUGE_0350 350 -> 358,
  compared with 5595's head run of the pin (fast `--shorten` DLL `4882ddac`, final-summary `8b940145`; copied to the work
  folder by hash); the three debug builds 350 -> 360.
- oldpc grade A (a second grant from MC-B after the LTO): three arms base, t75, t74 (release-pgo), 12 interleaved
  rounds with rotation per window, G = `VP55-HUGE_0350-B` timed 351..358 and L = `HI-0771-LC21B55-T200` timed 201..210
  (30.4's windows), AI logging off, statistics logging on; statscmp of round 1 of each take against base; six sampled
  profiles (G and L of base, t75, t74).

**34.5 Builds [L, workstation, 2026-12-15 00:03-00:27 EST, light builds under OWNER PLAYS #43747 (MC #43756), below
normal, one at a time through quietlock run, `--jobs 4`; `build.sh`, `builds.txt`].** No LTO, functional only, never
timed. All exit 0, 0 errors, 0 unresolved, narrowing 796 (baseline 809, **0 new**):

| Kind | Tree | Result |
|---|---|---|
| fast75 / fast74 | take heads `81cbe3793` / `7510ef3cd`, `build.py --unlocked --config fast --shorten`, 5.5 stubs | DLLs `7be481b1...` / `0fa145c5...`; 113-118 s |
| cbase / c75 / c74 | the counting trees (34.4), fast without `--shorten`, `CL=-DVP64_SPEED_P3_COUNT` | `f903dc31...` / `1f124afd...` / `bb8faa0a...`; 115-134 s |
| dbgbase / dbg75 / dbg74 | the pin / the two takes, `build_all.py --config debug --offline --unlocked` + `server/build_server.py --config debug --no-proxy --unlocked` (VPDEBUG, `VP64Server.exe`) | `4bcc99ec...` / `4c301bdc...` / `1b9878ca...`; 179-195 s |

**34.6 Behaviour sign [L, oldpc job `20261215-001545-277d`, 2026-12-15 00:17-00:21 EST, MC-B's grant #43757, quiet and
alone (foreign cores 0.079); memprobe `20261215-001400-d657` 6.55 GB free commit; evidence
`server/evidence/5598/oldpc-277d/`, table by `count_table.py`].** The three counting DLLs (fast, never timed) each played
G (`VP55-HUGE_0350-B` 350 -> 359) and L (`HI-0771-LC21B55-T200` 200 -> 211) once, VP 5.5.1 test data, server.exe
`ee255619`. Counts are cumulative from the load to the last turn written (G 357 in every arm; L 210, c75 209). Each take
changes play from its first turns (statscmp against cbase: c75 G from turn 352, L from 202; c74 G from 350, L from 201),
so after the first turns the arms play different games and their counts are not paired turn by turn.

| Counter | G pin | G #13875 | G #13874 | L pin | L #13875 | L #13874 |
|---|---|---|---|---|---|---|
| endings checked by the support search (`SU_CHK`) | 21,796 | 22,015 | 23,242 | 52,677 | 44,775 | 51,250 |
| ... refused by support placement (`SU_REJ`) | **2,673** | **53** | 2,550 | **368** | **98** | 1,037 |
| support move-plot sets built (`SU_MOVEPLOTS`) | 314 | 379 | 317 | 1,085 | 1,002 | 967 |
| ... the unit's own plot beyond distance 6 (`SU_OWNFAR`) | 29 | 20 | 21 | 14 | 14 | 15 |
| ... own plot kept (`SU_OWNKEPT`) | 0 | **20** | 0 | 0 | **14** | 0 |
| ... no plot left (`SU_NOPLOT`) | 11 | 0 | 8 | 4 | 0 | 7 |
| full support searches with no position (`SU_FULLNO`) | 5 | 2 | 3 | 12 | 14 | 8 |
| tactical searches (`DE_SEARCH`) | 1,136 | 1,121 | 1,134 | 2,272 | 1,976 | 2,246 |
| ... completing no candidate (`DE_NONE`) | 640 | 600 | 629 | 1,028 | 875 | 1,028 |
| ... none after 5,000+ positions (`DE_NONE5K`) | 0 | 0 | 0 | 0 | 0 | 0 |
| positions used, hundreds (`DE_HPOS`) | 1,492 | 1,511 | 1,564 | 2,264 | 2,033 | 2,370 |
| endings refused (`EP_BAD`) / with a problem unit (`EP_BADU`) | 43,669 / 15,493 | 42,782 / 17,020 | 41,717 / 13,580 | 75,120 / 32,994 | 64,072 / 25,907 | 77,814 / 32,387 |
| end-turn checks where #13874's reduced discount applies (`DD_ELIG`) | 136,484 | 156,682 | 45,619 | 237,113 | 215,948 | 56,209 |
| `FindAndExecuteBestUnitAssignments` calls / plans executed / failed executions (`TS_CALL` / `TS_EXEC` / `TS_EFAIL`) | 557 / 423 / 46 | 562 / 444 / 46 | 550 / 422 / 48 | 1,453 / 1,053 / 155 | 1,219 / 942 / 152 | 1,428 / 1,036 / 156 |

**#13875 acts as upstream describes**: on the pin a support unit's own plot beyond distance 6 is dropped every time
(29 sets in G, 14 in L; 11 and 4 sets then hold no plot at all), and support placement refuses 2,673 (G) and 368 (L)
tactical endings; with the take the own plot is kept in every such set (20 of 20, 14 of 14), no set is empty, and
refusals fall to 53 (-98 %) and 98 (-73 %), while the endings checked stay of the same order (+1 % G, -15 % L in a game
that has diverged). In G the plans executed rise 423 -> 444 (+5 %, 398 calls ending with a plan against 377). The
case is common in these late windows, unlike upstream's single replayed turn.
**#13874**: the dead-end case upstream counts (a search completing nothing after 5,000 or more positions) does not occur
in either window on any arm (searches here use about 130 positions on average: `DE_HPOS` / `DE_SEARCH`); searches that
complete nothing move G 640 -> 629 (-1.7 %) and L 1,028 -> 1,028 (0 %), positions +4.8 % (G) and +4.7 % (L), refused
endings -4.5 % (G) and +3.6 % (L). The reduced discount applies in 45,619 (G) and 56,209 (L) end-turn checks with the
take (the pin's 136,484 / 237,113 count the same condition with the pin's per-unit counts, which also grow after the
first completed candidate; the take stops counting there). So #13874 acts often but shows no dead-end reduction in
these windows; section 35 has the rest.

Release-pgo [L, 0136 LTO START #43877 / END #43892, 2026-12-15 05:22-05:38 EST, below normal, `--jobs 8`, the pin's
profile `vp64-ee1082679` (`beb75242...`), `--profile-unlocked`]: base (the pin) `890438f2482cc4d5...` 355 s, t75
`82791cf433142434...` 322 s, t74 `03d341931b8c4449...` 304 s (link 260-300 s each); 0 errors, 0 unresolved; PGO unmatched
0 / 1 / 2 of 30,173 functions (the changed tactical functions; threshold 1 %).

**34.7 Identity [L, 0136 SLOT START #43893 / END #43900, 2026-12-15 05:38-05:51 EST, headless `run_server.py --load`,
VP 5.5.1 data, a copy of HUGE_0350 (SHA-256 `87fbdfec...`) 350 -> 358, fast `--shorten` DLLs in copies of 5595's server
bin (server.exe `ee255619`); control 5595's head run of the pin (fast DLL `4882ddac`, final-summary `8b940145`, copied by
hash); `ident.sh`, `ident-cmp.log`].** Both takes exit 0 (48 s, 46 s), 0 Lua errors, `CvAssert.log` only the pin's two
stock asserts (CvGame.cpp 6101, 6195). Both change the game on purpose, and visibly by turn 358:
- **t75 (#13875)**: `final-summary.txt` differs for 7 of 8 majors and 5 city-states (e.g. Egypt gold 2353 -> 2676 and
  units 66 -> 69; America gold 3868 -> 4709; Persia units 111 -> 107; Venice cities 9 -> 10, pop 190 -> 210) and
  city-state 33 is destroyed (alive on the pin); body 36,721,860 B against the pin's 36,735,158 B.
- **t74 (#13874)**: the same kind of spread (America gold 3868 -> 2482; Venice cities 9 -> 10, pop 190 -> 210;
  Ethiopia units 67 -> 68), city-state 33 destroyed as well; body 36,694,461 B.
The release-pgo series' statscmp is in 34.8.

**34.8 Turn time, grade A [L, oldpc, job `20261215-054043-aa62`, 2026-12-15 05:42-06:12 EST, MC-B's grant #43895;
evidence `server/evidence/5598/oldpc-aa62/`].** One quiet job, the three release-pgo arms of 34.5 (server.exe
`ee255619`), VP 5.5.1 test data, AI logging off, statistics logging on; 12 rounds interleaved, the order rotated each
round, one process at a time; seconds per AI turn = the mean of `turn-times.tsv` over the timed turns (boot and load
excluded: G 5.2-5.3 s, L 3.5-3.6 s in every arm); `perf/tbjobs/analyze.py --ref base` (`analyze-G.txt`, `analyze-L.txt`).
The job ran alone (foreign cores 0.088, no `refused` line); `windowcheck.py` flagged 2 windows (05:43-05:45, svchost and
MsMpEng at 0.41 cores), and every verdict is the same with the flagged runs left out (`windowcheck-series-*.txt`).
oldpc's free commit before the submit: 6.7 GB (memprobe `20261215-053937-cdfc`; floor 6 GB).

| Window | base s/turn (sd, cv) | t75 = #13875 | t74 = #13874 |
|---|---|---|---|
| G `VP55-HUGE_0350-B` 351-358 | 2.703 (0.018, 0.68 %) | 2.700: -0.11 % (95 % CI -0.67 .. +0.44 %), not significant; flagged out -0.09 % | 2.629: **-0.074 s, -2.73 % (CI -3.30 .. -2.17 %)**, significant; flagged out -2.87 % |
| L `HI-0771-LC21B55-T200` 201-210 | 1.561 (0.006, 0.38 %) | 1.567: +0.43 % (CI -0.26 .. +1.11 %), not significant; flagged out +0.19 % | 1.558: -0.18 % (CI -0.48 .. +0.13 %), not significant |

Smallest detectable differences: G 0.020 s, L 0.006-0.014 s. Peak working set G 224 / 218 / 215 MB, L 187 / 191 / 194
MB (base / t75 / t74). The games (statscmp of round 1's stats.db against base, every table): t75 DIFFERENT from turn
352 (G) and 202 (L), t74 from turn 350 (G) and 201 (L), as in the count job (34.6).
**Why t74 is faster on G [L, one sampled profile per window and arm, `perf/sampler` 10 ms; `delta-G-t74.txt`, inline-aware
`share.txt`; I for the cause].** Not from cheaper tactical searches: `TacticalAIHelpers::FindBestUnitAssignments`
(inclusive) is 3.59 G cycles on the pin and 3.52 G with t74, `CvTacticalPosition::makeNextAssignments` 2.38 -> 2.41 G.
The profile's total falls 41.0 -> 40.1 G (-2.2 %) through work outside the tactical AI (`CvGameTrade::UpdateTradePathCache`
self 2.44 -> 1.99 G, `TradePathLandCost` 1.69 -> 1.38 G, the army path step checks and the builder AI), and the per-turn
means differ most on the last timed turn (358: 2.827 -> 2.318 s). With #13874 the game differs from the first timed
turn (a city-state is destroyed by 358, 34.7), and the different board costs less there; the counting run (34.6) shows
4.7 % more search positions, not fewer. So the -2.7 % is a property of this game's branch, not a speedup of the change;
on L, the other window, it is -0.18 %, not significant. No speed claim is made (no `research/08-performance` row).
#13875: no cost or gain within 0.4-0.7 % in either window.

**34.9 Debug runs of 10 turns: no assert from either change [L, the same SLOT #43893].** The x64 debug builds of
34.5 (VPDEBUG, `VP64Server.exe`): dbgbase (the pin, `4bcc99ec...`), dbg75 (`4c301bdc...`) and dbg74 (`1b9878ca...`)
each played a HUGE_0350 copy 350 -> 360 (211 s, 204 s, 208 s, exit 0, 0 Lua errors). Each `CvAssert.log` holds exactly
the pin's two stock asserts (CvGame.cpp 6101 "Failed to generate diplo response query" and 6195, LEADER_WASHINGTON);
the assert sites of dbg75 and dbg74 equal dbgbase's. Their games differ from dbgbase's by design (as 34.7; in dbg74
city-state 30 is destroyed by turn 360).

**34.10 Recommendation for 5598 (the MC decides, D44, D358).** Neutral on turn time (G -0.11 %, L +0.43 %, neither
significant), no new assert in a 10-turn debug run, save format unchanged, and a clear behaviour sign: the support
search no longer refuses almost every tactical ending when a General waits beyond distance 6 (refusals G 2,673 -> 53,
L 368 -> 98; the case occurs in both late windows). **Take with the next pin batch.** The branch is on ee1082679
(x64-0.1b9b-pins) and merges cleanly onto the current pin `0ad1ec653` (34.3). Not for 5.4.8 (AI behaviour). Not
verified: D24 of the take (the batch's D24 covers it), that the AI plays better (only that its plans with support units
are no longer refused), other saves and phases of the game; no i0 build.

## 35. #13874 (the danger discount shrinks after repeated end-position failures of one unit) on the VP 5.5.1 x64 pin ee1082679 (ticket 5597, 2026-12-15)

Upstream VoxPopuliTeam/Vox-Populi #13874 (CIVITAS-John, trusted list D358), "Reduce tactical danger discounts after
repeated end-position failures": one commit `4688b5fe9ea8b3c26157f65cb7decab314d7816b` on upstream `1301e9ec5`,
CvTacticalAI.cpp +16 -4, patch id `4879c5ca`; compiled only upstream. The author's own words: evidence for fewer dead
ends, "not a demonstrated speed or gameplay improvement" (his simulator: dead-end searches 1,875 -> 1,486 over 1,199
paired three-turn starts; positions 270.43 M -> 267.46 M). **Still open when taken.** Measured in 5598's plan (34.4);
branch in 34.3; evidence `server/evidence/5598/`; acceptance `server/evidence/5597/acceptance.txt`.

**35.1 What it changes [C, the x64 pin and the PR].** The tactical search checks at each step whether a unit could
probably end its turn where it was put (`CvTacticalPosition::canProbablyEndTurnAfterAssignment`); the danger there is
discounted by the aggression level (`iDanger /= max(1, aggression)`) because a later move may still kill the threat.
The take keeps that discount, except for a unit that has already caused refused endings in this search
(`gBadUnitsCount`, per unit) and whose XP is at or above the median (`gMedianUnitXP`; less experienced units can still
use the final check's loss allowance): its discount is scaled by `width / (width + failures)`, width =
`gTacticalSearchWidth` = the search's `iMaxBranches` (the handicap's tactical branch count, 2..9), so the discount halves
after one width of failures. Second hunk: a refused ending counts against its unit only while no candidate has been
completed yet (`completedPositions.empty()`); on the pin it counted always. The retry without problem units (the units
in `gBadUnitsCount` when the search completes nothing) reads the same counts as before in that case, since a search
that ever completed a candidate keeps it. New global `int gTacticalSearchWidth`, set at each search start. Save format
unchanged (no saved field; the counts are cleared per search). Not for 5574.

**35.2 Branch and builds [C, L; 34.3, 34.5].** `take/upstream-13874-x64-551` `7510ef3cd5636d1ba5e3802a8ab73467e3293d22` on
ee1082679 (pushed 2026-12-15 00:08 EST): the PR's commit (John Chen, author date kept, no cherry-pick line, patch id =
upstream's) + a numbers-only `#line` commit (all 32 `#line` lines of CvTacticalAI.cpp; the check passes at the head);
merges cleanly onto the current pin `0ad1ec653`. Fast `--shorten` exit 0 (narrowing 796 / 0 new, `0fa145c5...`), x64
debug exit 0 (`1b9878ca...`), release-pgo with the pin's profile exit 0 (2 of 30,173 functions unmatched,
`03d34193...`). Save format unchanged. No 5.4.8 branch (AI behaviour, D398-D405).

**35.3 Behaviour sign [L, 34.6, counting build c74].** The changed discount acts often: 45,619 (G) and 56,209 (L)
end-turn checks use the reduced discount. Upstream's measure, searches that complete nothing after 5,000 or more
positions, does not occur in these windows on any arm (searches use about 130 positions on average). Searches that
complete nothing: G 640 -> 629 (-1.7 %), L 1,028 -> 1,028; positions +4.8 % (G) and +4.7 % (L); refused endings -4.5 %
(G), +3.6 % (L). The games diverge from the first timed turn, so these counts are not paired turn by turn. No dead-end
reduction is seen here; neither is a harm (the TS_* counts, plans executed G 423 -> 422 and L 1,053 -> 1,036, move with
the game).

**35.4 Identity, turn time, debug run [L].** HUGE_0350 350 -> 358 (34.7): final-summary and body DIFFER (by design;
city-state 33 destroyed). Grade A (34.8): G -2.73 % significant but explained by the diverged game's cheaper turns outside
the tactical AI, not by the change's searches; L -0.18 %, not significant. x64 debug 350 -> 360 (34.9): only the pin's
two stock asserts.

**35.5 Recommendation for 5597 (the MC decides, D44, D358).** The change is safe to take (no assert, no save change,
no cost on time) but shows no benefit on our builds and windows: upstream's dead-end case does not occur in these late
games, and the author himself claims no proven speed or play gain. It changes AI decisions from the first turn. Options:
(a) take it with the next pin batch on the author's reasoning (fewer fallbacks to the non-tactical path where long
dead-end searches happen, e.g. crowded fronts we did not measure); (b) leave it out until a save with dead-end searches
shows a gain. Recommendation: **(a) take** — trusted author (D358), neutral here, and it touches only the discount of
units that have already failed; but the MC's call, since no gain was measured. Not verified: a game state with 5,000+
position dead-end searches, D24 of the take, other saves; no i0 build.

## 36. #13876 (observers get a team no civ in play is on): its CvGame.cpp part on beta 9's VP 5.5.1 pins as pin batch 3, and on the 5.4.8 hotfix pins (ticket 5599, 2026-12-15)

Upstream VoxPopuliTeam/Vox-Populi #13876 (JohnsterID, trusted list D358), "Keep observers off the teams of civs in play":
one commit `396f34cc6798ce3c66a4c140a85908df9ff7941c` on upstream `1301e9ec5` (#13859), `CvGame.cpp` +35 -1,
`CvTeam.cpp` +4 -4, `git patch-id --stable` `7513f034` (its `CvGame.cpp` part alone `f4c21178`). **Open when taken**
(2026-12-15 00:4x EST, head unchanged since 2026-12-15 05:17 UTC). Evidence and scripts: `server/evidence/5599/`
(5595's form, section 33; the runbook's 5599 paragraph).

**36.1 What the PR fixes [C, the PR's text and code].** `CvGame::InitPlayers` turns every closed major slot into an
observer slot on `OBSERVER_TEAM` (= `MAX_MAJOR_CIVS - 1`, the last major team, team 21 on the 22-civ build, 42 on the
43-civ build). When the civ of the last major slot plays (Advanced Setup can close an earlier slot), or when an MP lobby
puts a civ on an observer's team, a playing civ shares a team with an observer slot. Upstream's stock
`CvTeam::updateTeamStatus` made the whole team an observer team as soon as ONE member observed, so that civ was neither
major nor minor, saw the whole map, and the game stopped at the first city-state quest for it
(`CvMinorCivQuest::IsComplete`'s major check). The PR (a) gives such observers "the last team that no civ in play is on"
(`GetFreeObserverTeam`, from `OBSERVER_TEAM` down; `IsTeamInPlay` reads the major slots' pregame status and team) and
(b) makes a team observe only if all its members do. The author's runs: crash on turn 5-6 on master, 14-25 turns clean
with the fix (single player, LAN, a save made on master), no desync with forced resyncs, a normal game identical.

**36.2 Part (b) is already on every VP64 pin: 5386's fix of the same crash [C, `read_5599.sh`, `read.log`].** VP64
fixed this stop on 2026-12-08 from the player report upstream #13822 (ticket 5386, crash table K70,
`player-limits.md` 11): `22a12e2bc` "Keep a team with a playing civ out of observer status" makes
`CvTeam::updateTeamStatus` mark a team observer only when all members are observer slots (same rule as the PR's (b)),
writes one `CustomMods.log` line per mixed team, and adds `#line 3080` (3000 on 5.4.8) after the function. It is on all
four pins of this ticket (x64 `ee1082679`, i0 `5fa48f5aa`, x64-548 `d8c97f749`, i0-548 `26c251e5d`; shipped since beta 8
and 0.1b8h1). So on VP64 **the crash route of #13876 is already closed**; the PR's (b) hunk conflicts with 5386's text.
`InitPlayers` is text-identical at the four pins and the PR's base.

**36.3 What part (a) still changes on VP64 [C for the code; I for the live effect, not reproduced].** With 5386 alone the
civ stays major, but a closed earlier slot (or an MP-lobby observer) is still a MEMBER of that civ's team:
- VP's tech cost: `CvTeamTechs::GetResearchCost` multiplies by `100 + TECH_COST_EXTRA_TEAM_MEMBER_MODIFIER *
  (getNumMembers() - 1)` (CvTechClasses.cpp 2527 at the x64 pin), the define is 100 in VP (`DefineChanges.sql` 358), and
  `getNumMembers` is `m_members.size()`, observers included: the civ pays double for every tech [C: formula; the member
  list holds the observer, as 5386's save showed {14, 41}].
- An observer slot that shares a playing team sees that team's view (5386's noted corner).
With (a), such an observer is put on a team no major in play is on, so neither happens in a new game. A save made
with a shared team keeps it (InitPlayers runs only for a new game: `CvGame::init2`), as the PR says.
**Side finding, not changed [C]:** `IsTeamInPlay` reads the MAJOR slots only (`iI < MAX_MAJOR_CIVS`); K70's save also had
city-state 43 on team 42 = `OBSERVER_TEAM` of the 43-civ build (a World Builder map's team numbers), so on such a map
`GetFreeObserverTeam` can still return a city-state's team; 5386's rule keeps that team playing. An upstream note is the
owner's call (D344).

**36.4 Branches [C, `pick_5599.sh`, `pick.log`, `privacy.log`].** Own `--shared` clone `C:/c5-64bit-work/5599/fork`
(`clone_5599.sh`, handle identity). `git cherry-pick` of `396f34cc6` without `-x`; the `CvTeam.cpp` conflict resolved to
the pin's text (`checkout --ours`; VP64's version is the same rule, with its log line and `#line`), so each take is the
PR's `CvGame.cpp` part only: changed lines = upstream's byte for byte, patch id `f4c21178` = upstream's `CvGame.cpp`
part on all four (not the whole commit's `7513f034`). Author JohnsterID and the author date kept, committer the handle,
no cherry-pick line (D95); upstream's message kept with one added paragraph ("VP64: the CvTeam.cpp part of this change is
already in VP64 ..."). `CvGame.cpp` has no `#line` at any pin; `CvTeam.cpp` is not changed (its one `#line` reads as at
the pin). The batch 3 pin branches are the 5.5.1 take commits themselves (one take, 5562's form).

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13876-x64-551` = `x64-0.1b9c-pins` | x64-0.1b9b-pins `ee1082679` | `0ad1ec65396e48434e5887f74bd232b44e80580a` (Release-5.5-168-g0ad1ec6539, fingerprint `7685889d...` 508 files) |
| `take/upstream-13876-i0-551` = `i0-0.1b9c-pins` | i0-0.1b9b-pins `5fa48f5aa` | `fb63ac22c52c9650124800d984362fe2cfbe952e` (Release-5.5-118-gfb63ac22c5, fingerprint `4267f887...` 486 files) |
| `take/upstream-13876-x64-548` | x64-548-0.1b8h2 `d8c97f749` | `fa181f827d7d59a641da88552d7b2ee37a116e0e` |
| `take/upstream-13876-i0-548` | i0-548-0.1b8h2 `26c251e5d` | `c6c5c3ad44925c6d286bb945a696a257e806c0bb` |

**36.5 Save format (D239) [C].** The take changes pregame team numbers of observer slots at a new game's start only; no
field is added to or read from a save (`CvGame::Serialize`, `CvTeam` and `CvPreGame` untouched). Saves are unchanged in
form; old saves load as before (a shared team in an old save stays, 36.3).

**36.6 What the pin feeds [C/L, 2026-12-15 00:5x EST].** (a) `deps/dll.lock`, `deps/i0.lock` moved to the batch 3 heads
(fingerprints from git and from a git archive copy equal, `srccopy.log`). (b) Purity (`purity_5599.sh`, `purity.log`):
derive at 0ad1ec653 170 kept, 0 dropped; `AUDITED_AT` moved; re-baselined, `cmp_baselines` 170 identical (24 with moved
lines: CvGame.cpp's citations after `InitPlayers`, +34 lines); `gen_pure_list --check` OK; `test_purity_drops` 19 passed
(5.5), 18 + 1 skipped (5.4.8). (c) The i0 `-ia` patch: `ia-5fa48f5aa.patch` applies unchanged on `fb63ac22c` (1 of 1, 26
files); copied as `tools/release/ia/ia-fb63ac22c.patch` (same bytes, SHA-256 `16aab7c0...`) with its README row; then
`iapatch.py --commit fb63ac22c...` picks it by pin (`iapatch.log`). (d) `proxy/model` (`regen_model --write`,
`model-report.txt`): EQUAL; only the commit and scan stamps moved. (e) The DB import coverage test on the head's fast DLL:
3 passed.

**36.7 Light builds [L, 2026-12-15 00:50-00:57 EST, workstation, below normal, one at a time through quietlock run,
`--jobs 4`, no desk place (the brief), `fast_5599.sh`, `fast.log`].**

| Build | Result |
|---|---|
| x64 fast of the head `0ad1ec653` (locked, plain copy, 5.5 stubs, `C5_RELEASE=Release-5.5.1`) | exit 0, 0 errors, 0 unresolved, narrowing 796 (baseline 809, **0 new**), DLL `d00dae53...` 13,937,152 B, compile 93 s |
| x64 fast of `take/upstream-13876-x64-548` `fa181f827` (`C5_VP_RELEASE=5.4.8`, 0.1b stubs) | exit 0, 0 errors, 0 unresolved, narrowing 794 (**0 new**), DLL `11bdff02...` 23,554,048 B, 175 s |
| i0 debug of `fb63ac22c` (`build_x86.sh`) | exit 0, DLL `37361c24...` 19,919,872 B, 34 s |
| i0 debug of `take/upstream-13876-i0-548` `c6c5c3ad4` | exit 0, DLL `47512032...` 26,644,480 B, 44 s |

**36.8 LTO place 1 [L, 0136 LTO START #43786, 2026-12-15 02:24-02:33 EST, `slot-lto1.log`].** pgo-instr of `0ad1ec653`
`eb1517aa...` 31,930,880 B (0 errors, 0 unresolved, narrowing 796, **0 new**; 302 s); i0 release of `fb63ac22c`
`2fd4c533df7b408bca3268a4ba83940c7682779135684600cac926c34781da35` 12,165,120 B (link 177 s; PDB `924baa5c...`; version
string "Release-5.5-118-gfb63ac22c5 Clean"), laid out for the MC as `C:/c5-64bit-work/5599/layouts/i0ship-fb63ac22`
(SHA256.txt, `sha256sum -c` OK) and named by `deps/i0.lock`'s `release` line; `test_pin_defaults`, `test_hi_coverage`
and `test_vp_release` then 57 passed, 13 skipped.

**36.9 Identity [L, 0136 SLOT START #43793, 2026-12-15 02:33-02:35 EST, headless `run_server.py`, fast DLLs, VP 5.5.1
data, copies of 0986's pin server bin (server.exe `ee255619`); `ident_5599.sh`, `ident-cmp.log`].**
- **Load arm**: a copy of the Release-5.5 reference save HUGE_0350 (SHA-256 `87fbdfec...`) 350 -> 358 with the head's fast
  DLL `d00dae53` against 5595's run of the same save with `ee1082679`'s fast DLL `4882ddac` (33.4): `final-summary.txt`
  IDENTICAL (`8b940145`), end body after the version string IDENTICAL (`898f0bee`, 36,735,158 B); `end.pregame.bin`
  differs only by the loaded copy's path (ticket number in the folder name, as 29.6); 0 Lua errors; `CvAssert.log` the
  pin's two stock asserts. Expected: a load does not run `InitPlayers`.
- **New-game arm** (the only path to the change): `continents-standard-fixed-seed.json` (8 majors, so closed slots 8..21
  pass through the new code) 0 -> 50 on both DLLs, 15-17 s each: `final-summary.txt` IDENTICAL (`072c00b7`),
  `end.pregame.bin` IDENTICAL (`58269c99`, 14,086 B: the slot and team table after `InitPlayers`, so every observer slot
  got the same team, `OBSERVER_TEAM`, as before), end body the same length (17,927,821 B) but 157 bytes differ: the game's
  GUID string (offset 21253, 36 characters), 16 bytes at 24395 (a second GUID-like block) and about 55 four-byte fields of
  the form `ffffffff <value> ff` holding 0, 0x172 or 0x204 (and a few larger values such as 0x0053ef6b) at different places
  in the two files. **They are run-to-run values** [L, 0136 SLOT START #43812, 02:44-02:45 EST, `ngcmp_5599.py`, `ngcmp.log`]: a repeat of both DLLs (ngpin2, nghead2) gives the same summary (`072c00b7`) and pregame (`58269c99`) on all four runs, and the end bodies of two runs of the SAME DLL differ just as much (ee1082679 twice: 154 bytes in 53 groups; 0ad1ec653 twice: 130 in 50); every byte where pin and head differ (157, and 127 for the second pair) lies inside those same-DLL differences. So the take plays a new game exactly as 0.1b9b does, up to the values a new game draws afresh in every run (its GUID and the like); a new game's end body is not a byte-identity check by itself.

**36.10 PGO profile [L, D338 record, the same SLOT #43793, 02:35-02:36 EST].** Trained headless, untimed, by
`train_5599.py` (5595's form), copies of the saves under `C:/c5-64bit-work/5599/train-saves`, VP 5.5.1 data, pgo-instr DLL
`eb1517aa...`: G `VP55-HUGE_0350-B` 350->355 32 s, L `HI-0771-LC21B55-T200` 200->210 35 s, S continents-standard fixed seed
0->50 15 s, all passed, 0 Lua errors (`train.log`). Profile `vp64-0ad1ec653.profdata` SHA-256
`2a87aecdb363e2d36fa1bd48398b212d10e9a34890d18a0d6bed80ffd03e9d1c`, 7,434,368 B, 30,174 functions (ee1082679's: 30,173;
the take adds two static helpers; that only one more function is profiled suggests one is inlined [I]), LLVM 19.1.7; kept as `<pgo_dir>/vp64-0ad1ec653.profdata`
(`C:/c5-64bit-work/keep/pgo`), named in `deps/dll.lock` and `tools/x64-dll/pgo/pgo.lock` (`pgo5599.py lock`,
`dll-lock-profile.txt`). The release that ships this pin attaches this file and its hash (D338).

**36.11 Release-pgo link [L, 0136 LTO START #43801, 2026-12-15 02:38-02:43 EST, `slot-lto2.log`].** `0ad1ec653` with
`vp64-0ad1ec653.profdata` (plain source copy, fingerprint matched): DLL
`0ad0695ee4795093b8782df770168a0c89befe6417adbd369d4ce268b9b5278` 17,238,016 B, 0 errors, 0 unresolved, narrowing 796
(**0 new**), unmatched 0 of 30,174 functions (threshold 1 %), every PGO diagnostic 0, link 248 s, peak 9.6 GB private.

**36.12 D24 [L, workstation, headless, 0136 SLOT #43812, `run_d10.py --games tiny,standard --allow-subset --jobs 1`,
2026-12-15 02:45-03:04 EST].** x64 release-pgo `0ad0695e...` of `0ad1ec653` in server.exe `ee255619` against the i0 release
`2fd4c533...` of `fb63ac22c`, VP 5.5.1 data: **PASS**, parts 1-3, tiny and standard (1103 s, 0 `refused` lines;
`server/evidence/5599/d24-551-report.txt`). Both D24 games are new games, so they ran the changed `InitPlayers` on both
the x64 and the 32-bit side. The huge game was not run (subset, as 5423, 5562, 5595). The take adds no saved field (36.5):
this is the batch's save compatibility proof (D239).

**36.13 Pushed, and for the next pin change.** The four take branches pushed 2026-12-15 00:58-00:59 EST after their builds;
`x64-0.1b9c-pins` and `i0-0.1b9c-pins` pushed 03:04 EST after D24 (both clean privacy checks; `push.log`). For the MC at
the merge: lay out `C:/c5-64bit-work/5599/layouts/i0ship-fb63ac22` into `<pins_dir>/dlls/` (named by `deps/i0.lock`'s
`release` line). The 5.4.8 take heads (`fa181f827`, `c6c5c3ad4`) wait for a 5.4.8 hotfix's pin move (D410; the MC's
call now that the take is a gameplay fix, not a crash fix). When upstream merges #13876 and a pin moves onto it, the
`CvGame.cpp` part arrives with it and `CvTeam.cpp` meets 5386's text again: keep 5386's version (same rule, with the log
line and `#line`) or take upstream's, one or the other. Not verified: a live game with a closed earlier slot (Advanced
Setup) or an MP-lobby observer on a civ's team, on either build (the headless spec has no closed-slot or lobby-team
setting that survives setup, 5386's note in `player-limits.md` 11; no multiplayer under HOLD #39025), so the tech-cost and
shared-sight effects of 36.3 rest on the code; the huge D24; a turn-time baseline on the new pin; the `-ia` DLL of
`fb63ac22c` (the release take builds it); the 5.4.8 and i0 debug DLLs were built, not played.

## 37. The TT package: #13871's travel-time map, rebuilt at a turn only after one of its inputs changed (ticket 5594, 2026-12-15)

Section 30.9's option (b), filed by the MC as ticket 5594 (p1 idea). Evidence and scripts: `server/evidence/5594/`
(README there; 5598's forms). Work folder `C:/c5-64bit-work/5594` (own fork clone, trees, builds, runs; not committed).

**37.1 What the map reads [C, the x64 pin 0ad1ec653: CvDistanceMap.cpp, CvAStar.cpp, CvPlot.cpp/.h].**
`CvDistanceMapByPathLength::Update` runs `GC.GetStepFinder().GetPlotsInReach` (PT_ARMY_MIXED, no player, 36 steps)
from every city of every living player and keeps, per plot, the smallest step count (`iPathLength` = the node's
`m_iTurns`, the number of steps of the cheapest path, not its cost) and that city's owner and id, in three maps (all
players, all majors, each major alone). With no player, `ArmyStepValidMixed` passes every plot, `CanEndTurnAtNode` is
true, and `ArmyStepCost` (and P5's PF14 copy `VP64P5ArmyStepCost`, which reads the same plot flags) depends only on the
target plot's `isRoute()` (a route type set: pillage is NOT read), `isRoughGround()` (`m_bRoughPlot`, written only in
`CvPlot::updateImpassable` and the save reader), `isWater()` (the plot type) and `isCity()` of both plots; its enemy-city
term needs a player (its `GetClosestCityDistanceInPlots` read refreshes the plots map, a function of the cities only).
`SCityTiebreak` decides an equal distance by the plot's OWNER first, then by the cities' existence and founding turns;
a later strictly shorter distance replaces the entry whole, so the owner of a plot leaves a trace only where the plot's
FINAL distance was reached by two cities (a tie). The cities' set, order, ids and founding turns change only with a
city founded or lost, which already calls `SetClosestCityMapDirty` on the pin.

**37.2 The package [C, fork branch `perf/speed-traveltime-5594-55`].** On VoxPopuliTeam/VP64, off the x64 pin
`0ad1ec653` (x64-0.1b9c-pins): `41da1c54b` = upstream #13871's commit `8576f5bd2` (author JohnsterID and the author date
kept, no cherry-pick line, D95) and the TT commit (VP64 package form: marker header `VP64SpeedTravelTime.h`, every change
inside `#if defined(VP64_SPEED_TT)`; CvGame.cpp, CvPlot.cpp, CvDistanceMap.cpp/.h; no `#line` lines in those files).
Each write of an input bumps one serial: `CvPlot::setRouteType` (route set <-> none), `updateImpassable` (`m_bRoughPlot`
changed), `setPlotType`, `setIsCity`, `setOwner` (only on a plot the last build marked: a tie at its final distance;
the marks are kept per build for the three maps), `CvGame::SetClosestCityMapDirty` (cities) and `CvGame::Read` (a load
into a running process). #13871's per-turn `SetDirty` is unchanged; `Update` keeps the map when the serial is the one of
its last build, else rebuilds. A kept map is the map a rebuild would make at that reader, so every reader sees #13871's
map at #13871's reader: the game must equal #13871's game byte for byte, which is what 37.4 tests. Defines:
`VP64_SPEED_TT_VERIFY` (every kept map rebuilt beside it and compared entry by entry, the rebuilt one used),
`VP64_SPEED_TT_STATS` (counts of rebuilds, kept maps and inputs that moved), `VP64_SPEED_TT_SPOIL_EVERY=n` (negative
control: every n-th needed rebuild skipped). Save format unchanged (nothing new is saved; the map never was). The
release build needs a `tools/x64-dll/build.py` MARKER_DEFINES row `('VP64SpeedTravelTime.h', ('VP64_SPEED_TT',))` when
taken (not in this ticket's touches; the measurement builds pass `CL=-DVP64_SPEED_TT`).

**37.3 Builds [L, 2026-12-15 10:31-11:04 EST, workstation, light on MC-B's word #44051/#44061 (one core: `JOBS=1
CMAKE_BUILD_PARALLEL_LEVEL=1`, below normal, quietlock run, one at a time), `build.sh`, `builds.txt`].** x64 fast of
`db6910b84` with `CL=-DVP64_SPEED_TT` (tt `15b36e00...`, `--shorten`: 0 errors, 0 unresolved, narrowing 796, 0 new),
+ `_STATS` (ttstat `f83bf2ec...`), + `_VERIFY _STATS` (ttver `45dd30b3...`), + `_SPOIL_EVERY=2` (ttspoil `a02337fe...`),
and #13871 alone on the same pin (`41da1c54b`, t71 `c323367b...`, 0 new narrowing); 360-416 s each on one core. `CL`
reaches clang-cl without appearing on build.py's logged command line (the TT symbols are in tt's PDB).

**37.4 The count: TT never keeps the map [L, oldpc job `20261215-110737-231b`, 2026-12-15 11:07-11:11 EST, MC-B's
grant 5594-O1 #44071, count-only (no timing claim), quiet, alone; evidence `server/evidence/5594/oldpc-231b/`].**
ttstat and ttver played G (`VP55-HUGE_0350-B` 350 -> 359) and L (`HI-0771-LC21B55-T200` 200 -> 211) once each, server.exe
`ee255619`, VP 5.5.1 test data. Every `Update` logged its inputs moved since the last build (`VP64SpeedDiffs.csv`, rows
`TT.ev`): **0 of 20 turn refreshes kept** (G 9, L 11); every Update rebuilt (G 15 = 1 after the load + 9 turn starts + 5
after a city change; L 14 = 1 + 11 + 2).

| Window | route set or removed, per turn | rough flips | owner changes (on a tie plot) | city plots / cities calls |
|---|---|---|---|---|
| G 351-359 | 5, 1, 3, 6, 7, 4, 2, 2, 4 (37 in all, at least 1 every turn) | 14 | 273 (127) | 10 / 80 |
| L 201-211 | 1, 2, 3, 5, 3, 2, 2, 4, 7, 1, 2 (34, at least 1 every turn) | 8 | 125 (77) | 3 / 68 |

Route flips alone (a road built where there was none, or removed; road -> railroad is not counted) force a rebuild at
every turn of both late windows, so no gate on "an input changed" can save anything there; the owner-of-a-tie
refinement (it cuts owner bumps to 47 % / 62 %) and the rough ground do not matter. Plots marked as ties per build:
about 4,200 (G 58,884 marks over 14 builds) and 3,100 (L) [L]. Games: ttstat's (TT) and ttver's (TT with every kept
map rebuilt, i.e. #13871's map) statistics databases are IDENTICAL (G 15 tables, 102,380 rows; L 16 tables, 71,467
rows), trivially, since no map was kept (`TT.keep` made no check). The planned workstation SLOT (identity against
#13871, save/load split) and the grade A series were not run (37.5).

**37.5 Result and decision.** The cheaper refresh by "rebuild only after a change" gives **0 %** of #13871's +3.0 % /
+3.6 % back in the late game [L, 37.4]; it could only help in early or quiet games where whole turns pass without a
road. Not built further (rule of the brief: no gain, ask first; MC-B #44081): no LTO builds, no oldpc grade A, the fork
branch `perf/speed-traveltime-5594-55` (`41da1c54b` + `db6910b84`) kept LOCAL in the work folder's clone, not pushed.
What might still pay, not measured [I]: (1) a per-city cache of reaches, recomputing only the cities whose search
touched a changed plot (exact; but a 36-step mixed-domain reach covers most of a landmass on a Huge map, so most cities
on the continent of each new road); (2) a cheaper rebuild itself (one search per player instead of per city), not
exact to `SCityTiebreak`'s order and the step-count semantics without its own proof; (3) every N turns: not
consistent across a load or a hot-join (the map is not saved; saving it changes the save format, D239). #13871 stays
out of the pins (30.9 decision (c)). Decision (MC-B, 2026-12-15 11:13 EST, 0136 #44082): STOP as a dated negative
result, so nobody retries this gate; the MC decides 5594's fate (closed, or a new ticket for option (1)). Where the
code lives: the fork clone `C:/c5-64bit-work/5594/fork`, local branch `perf/speed-traveltime-5594-55` at `db6910b84`
(parent `41da1c54b`, #13871), NOT pushed to VoxPopuliTeam/VP64; scripts and the count evidence in `server/evidence/5594/`.

## 38. #13424 (the tactical search skips ranged-attack lists for melee units and copies of move-plot sets) on the VP 5.5.1 x64 pin 1ce8dcba5 (ticket 5614, 2026-12-15)

Upstream VoxPopuliTeam/Vox-Populi #13424 (CIVITAS-John, trusted list D358), "Avoid unnecessary work in tactical movement
and ranged attack caches": open since 2026-10-11, reworked and renamed 2026-12-15 (16:47 EST, fork watcher); one commit
`ef1daa3f1284d4a49ae21fec56811251bc03747d` on upstream `1301e9ec5`, CvAStarNode.h +1, CvTacticalAI.cpp +17 -12,
`git patch-id --stable` `ee2cc4a6`; no measurements stated in the PR. **Still open when taken**: the take is the PR
head's commit. Evidence and scripts: `server/evidence/5614/` (5598's forms, README there). Work folder
`C:/c5-64bit-work/5614` (own fork clone, trees, builds, runs; not committed). Not for beta 9 (its cut is 2026-12-15
18:00 EST): the next pin batch.

**38.1 What it changes [C, the x64 pin 1ce8dcba5 and the PR].** Three places of the tactical search (`CvTacticalAI.cpp`;
line numbers at the pin):
- `CvBasePosition::getReachablePlotsForUnit` (7762; called for every unit's move choices, 9986 and the support search
  12330): the lookup key into `gReachablePlotsLookup` was built as `SPathFinderStartPos key(unit, freedPlots.read())`,
  which COPIES the position's freed-plot list (`PlotIndexContainer`, a `vector<int>`) into the key; the take builds it with
  the pin's existing `SPathFinderStartPos::LookupOnly` constructor, which borrows the list (the form the pin already uses
  at 11207 and 12785). Hash and equality read `GetFreedPlots()` either way: the same entry is found.
- `CvTacticalPosition::updateMoveAndAttackPlotsForUnit` (11201; per available unit at every lazy move-plot update,
  `updateMovePlotsIfRequired` 10522) and `CvSupportPosition::updateMovePlotsForUnit` (12778): on a cache miss the pruned
  move-plot set (`ReachablePlots`: a `vector<SMovePlot>` of 16 B entries and a `vector<pair<int,size_t>>` index) was
  copy-assigned into the map entry; the take swaps it in (a new `ReachablePlots::swap` in CvAStarNode.h, swapping both
  vectors). The local set is not read after the store. The map keeps the local vectors' capacity instead of an exact-size
  copy; the map is cleared at every search start (13289), so the slack lives one search at most.
- the end of `updateMoveAndAttackPlotsForUnit` (11294-11304): the range-attack list of the unit's start plot
  (`TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(pUnit, pStartPlot, true, true)`, the ring of `max(1, GetRange())`
  plots checked for an enemy and `canEverRangeStrikeAt`) was looked up and, on a miss, built and stored in
  `gRangeAttackPlotsLookup` for every unit; the take does this only when `pUnit->IsCanAttackRanged()` (`GetRange() > 0 &&
  GetBaseRangedCombatStrength() > 0`, CvUnit.cpp 31733). The list's only reader, `getRangeAttackPlotsForUnit` (9918), is
  called at 10053 behind `pUnit->IsCanAttackRanged()`, so no reader ever saw a melee unit's list [C: every use of
  `gRangeAttackPlotsLookup` at the pin: 47 (definition), 6243 (P3's TA11 recorder, below), 9922, 11296-11303, 13290 (clear)].
  VP64's code on the path: TA11's `Scalars` (6229-6245) records the address of the unit's range-attack entry (0 when
  none) as one of the inputs that must repeat; with the take a melee unit's entry is always absent (0), which TA11
  compares as consistently as the pin's address. TA11 is not in the product (`tools/x64-dll/build.py` MARKER_DEFINES:
  "P3's TA11 and TA17 stay off"); the product's `VP64_SPEED_P3` does not touch these lines.
So every answer the search reads is unchanged: the take is exact by construction, and the games must be identical to
the pin's (38.6 tests it).

**38.2 Save format (D239) [C].** No saved field: `gReachablePlotsLookup` and `gRangeAttackPlotsLookup` are file-scope
caches cleared at every search start (13289-13290), never serialized; `ReachablePlots::swap` adds a method, no member.
Not for 5574.

**38.3 Branch [C, `mkfork.log`, `pick.log`, `privacy.log`].** Own `--shared` clone `C:/c5-64bit-work/5614/fork`
(`mkfork.sh`, handle identity, D329), the pin from VP64's branch x64-0.1b10a-pins at `1ce8dcba5` (5603's beta 10 pin
batch 1, pushed 2026-12-15 14:17 EST, MC-B's line). `git cherry-pick` without `-x` of `ef1daa3f1` onto `1ce8dcba5`: author
John Chen and the author date kept, committer the handle, no cherry-pick line (D95); clean; patch id `ee2cc4a6` =
upstream's; changed lines byte for byte upstream's. The pick moves 24 `#line` lines of the VP64 package blocks after it
(-1 line at 7765, +5 at 11289, +1 at 12834), so the branch carries a numbers-only commit (`line_check_0986.py --fix`; 32 `#line`
lines, the check passes at the pin and at the head; CvAStarNode.h has none). No 5.4.8 branch (a speed change, not a
crash or a per-turn desync: D398-D405); no i0 branch (none asked).

| Branch (new, VP64) | Base | Commits | Head |
|---|---|---|---|
| `take/upstream-13424-x64-551` | x64 pin `1ce8dcba5` (x64-0.1b10a-pins) | #13424 `ae0ba2eb6` (patch id `ee2cc4a6` = upstream's) + `#line` commit | `4857c9c0e21d961bdb9deca8a168d086f5c976a2` (pushed to VP64 as a new branch 2026-12-15 17:40 EST after the fast build and `privacy.sh`, `push.log`) |

**38.4 Plan, cut short by the count (MC-B's lines on 0136, #44200/#44201).** Count first on the workstation (one headless
server, below normal, copies of the two reference saves; one place on the desk), and STOP before any timing if the count
shows no gain worth an oldpc grade A series (5594's rule, section 37). The count showed none (38.5), so the oldpc series,
the release-pgo link, the x64 debug run and D24 were NOT run (38.7 lists what they would take).

**38.5 The count [L, workstation, 2026-12-15 17:31-17:35 EST, desk 0136 GAP START #44203 / END #44205 (place 40 of the
MC's order #44201), headless `run_server.py --load`, VP 5.5.1 data, server.exe `ee255619` (a copy of 5603's `in/bin`),
untimed; evidence `server/evidence/5614/count-ws/`, table by `count_table_5614.py`].** Two counting DLLs, fast (no LTO,
no PGO), `-DVP64_SPEED_P3_COUNT`, one core, below normal (`builds.txt`): cbase = the pin 1ce8dcba5 + `count_patch_5614.py`
(`da480a5c...`, 343 s), c24 = the take head + the same 80 added lines (`be38da47...`, 342 s). The patch adds plain
counters and `__rdtsc` sums at the three places of 38.1 (KEY: key + find in `getReachablePlotsForUnit`; RA: the whole
range-attack block; ST: the two store statements) and an empty rdtsc pair per KEY call (34 cycles, subtracted per timed
section), and writes the cumulative values at every tactical search's end (rows `C5614K/R/C/E` of VP64SpeedDiffs.csv).
Shares are of the TSC span from the first to the last search end of the run, the emission removed (G 142.0 G cycles over
turns 350-357, L 107.4 G over 200-209); a fast counting build on the shared workstation: the SIZE of the work, not a timing
result (COMMON rule 23). Windows: G = a copy of HUGE_0350 (`87fbdfec...`, = oldpc's `VP55-HUGE_0350-B`) 350 -> 358, L = a
copy of `HI-0771-LC21B55-T200` (`3a660ea8...`) 200 -> 210. All four runs exit 0 (37-50 s), 0 Lua errors, `CvAssert.log`
only the pin's two stock asserts (CvGame.cpp 6135 and 6229 at this pin, the diplomacy responses of 34.9).

| Per run (G / L) | pin (cbase) | take (c24) |
|---|---|---|
| tactical searches | 1,121 / 1,976 | the same |
| `getReachablePlotsForUnit` calls (KEY) / with a non-empty freed-plot list (the pin copies it) | 429,400 / 455,451; 21,148 (4.9 %) / 42,869 (9.4 %) | the same counts (the take borrows the list) |
| KEY cycles, net | 0.023 G (0.016 %) / 0.029 G (0.027 %) | 0.019 G / 0.021 G |
| range-attack blocks (RA) / of them melee | 50,776 / 78,329; 20,390 (40 %) / 28,136 (36 %) | the same |
| range-attack lists built (misses) / for melee units | 7,137 / 10,602; **2,386 / 4,680** (33 % / 44 %), every melee list EMPTY | 4,751 / 5,922; **0 / 0** |
| RA cycles, net (of it melee blocks) | 0.019 G (0.005 G) / 0.027 G (0.008 G) | 0.016 G (0.002 G) / 0.021 G (0.003 G) |
| move-plot sets stored (ST: tactical + support) / plots each | 8,107 / 13,031; 26.7 / 14.1 | the same |
| ST cycles, net (pin: copy, take: swap) | 0.011 G (0.008 %) / 0.016 G (0.015 %) | 0.004 G / 0.007 G |
| the three places together | **0.053 G (0.037 %) / 0.072 G (0.067 %)** | 0.039 G / 0.049 G |
| **saved by the take (paired)** | | **0.014 G (0.010 %) / 0.023 G (0.022 %)** |

**#13424 acts as described**: no ranged-attack list is built for a melee unit any more (2,386 and 4,680 builds per window
gone, a third to a half of all builds), the stores swap instead of copying (ST cycles -64 % / -56 %), and the keys no longer
copy a freed-plot list (KEY -17 % / -28 %). Every melee list the pin built was empty (0 of 2,386 and 0 of 4,680), as
`canEverRangeStrikeAt` requires a ranged unit. **But the work it removes is tiny**: all three places together cost 0.04 % /
0.07 % of the run on the pin, and the take saves 0.010 % / 0.022 %, about 0.5 ms and 0.7 ms per AI turn on the workstation
[I: the TSC span over the same turns' summed `turn-times.tsv` (G 45.1 s, L 34.0 s), about 3.2 G cycles per second; these fast counting builds take 5.0-6.4 s (G) and 3.0-3.7 s (L) per turn]. The smallest differences oldpc's
grade A series resolved on the same windows are 0.020 s (G) and 0.006-0.014 s (L) per turn (34.8): the gain is 30-40 times
(G) and 10-20 times (L) below what a timing series could see. The span difference between the arms' runs (G 142.0 G
against 138.9 G cycles, L 107.4 G against 107.1 G) is the workstation's run-to-run spread (one run each, beside a
one-core build), not the take.

**38.6 Identity [L, the same runs].** The take plays the same game: every count of the pair is equal (searches, KEY calls,
RA blocks, stores, plots stored; `count_table_5614.py` "counts paired: YES"), `final-summary.txt` is identical on both
windows (G `0f5b879d`, L `9e894db0`), and `end.body.bin` after the version string is identical (G `107aacc2`, 36,721,860 B;
L `8576bc63`, 28,785,158 B). On G both also equal 5603's head run of the pin 1ce8dcba5 (fast `--shorten` DLL `62d5801e`,
final-summary `0f5b879d`, body `107aacc2`; `C:/c5-64bit-work/5603/runs/head`), so the counters change nothing either.
This is the identity of 38.1's "exact by construction" on two late windows (18 turns, about 3,100 tactical searches);
D24 (tiny and standard) was not run (38.7).

**38.7 Recommendation for 5614 (the MC decides, D44, D358).** Exact (the same game on both windows, by construction and
by the runs), save format unchanged, no new assert in the four counting runs, and it acts as upstream says; but its gain is
0.01-0.02 % of a turn, far below anything measurable (no timing series was run, by MC-B's rule). D358 takes a trusted
author's change "once confirmed beneficial": this one is harmless but not measurably beneficial. **Recommendation: do
not take it on its own; let it come with upstream** (once merged there, it arrives with the next upstream sync of the pins
at no cost, and the branch shows it applies cleanly). If the MC prefers to take it now (for parity with upstream's
tactical code, should a later PR of the same author build on it [I]), the take branch is ready, and the remaining acceptance items are, in order: the release-pgo link of the take
with the pin's profile `vp64-1ce8dcba5` (`9e623886...`; one LTO place, about 5 min; the pin's own release-pgo DLL is
5603's `6cf1a5de...`, reproducible), an x64 debug build and a 10-turn debug run on a HUGE_0350 copy (about 4 + 4 min, a
SLOT), and D24 tiny + standard of the take's release-pgo DLL against the i0 pin's x86 DLL (`run_d10 --games tiny,standard
--jobs 1`, about 16 min, a SLOT; 5603's D24 of the pin with that x86 DLL `0900261c` passed): a PASS shows the take's x64
games equal to the pin's on both maps. No oldpc series is needed for a take that is not claimed as a speedup (no
`research/08-performance` row). Not for 5.4.8 (no crash, no desync). The fast `--shorten` build of the take: 38.8.

**38.8 Builds [L, workstation, 2026-12-15 17:18-17:39 EST, one at a time on one core (`JOBS=1`,
`CMAKE_BUILD_PARALLEL_LEVEL=1`), below normal (`bn.sh`), through quietlock run, no desk place (MC-B #44200); `build.sh`,
`builds.txt`].** All exit 0, 0 errors, 0 unresolved: cbase (the pin's counting build, 343 s, `da480a5c...`), c24 (the
take's counting build, 342 s, `be38da47...`), fast24 (the take head `4857c9c0e`, `build.py --unlocked --config fast
--shorten`, 5.5 stubs, 338 s, `11ad0fba...`; narrowing gate 796 sites, baseline 809, **0 new**). Not built (38.7): the
release-pgo and the x64 debug builds. Not verified: D24 tiny and standard, a debug run, other saves and phases of the
game (an early game with few melee units in tactical searches would save less), the i0 (32-bit) build.
