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
release build, the 32-bit i0 lines (the same code is likely there [I]). *(2026-12-16, ticket 5647: confirmed [C], the i0
pins have the same three `break`s; because only the x64 line took 5495 (section 27), beta 9's m43 parity pair diverged at
turn 297 on the first AI pact renewal over a limit; the i0 take is `task-5647-pact-renewal-i0-551` `bc0e22537`,
`stl-drift-sites.md` 13.)*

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
(D223); the MC added them (#42577), and #13831 (`task-5495-pact-renewal-551`, 23.5). *(2026-12-16, ticket 5647: #13831
went onto the x64 line only; the i0 batch below has no 5495, so beta 9's x64 and i0 pins differ in pact renewals and the m43
l30 pair diverged at turn 297, `stl-drift-sites.md` 13. The i0 take: `task-5647-pact-renewal-i0-551` `bc0e22537`.)*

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
`m_cityDistancePlots` is not touched by the PR (it does not depend on routes; **corrected 2026-12-20, 5871:** but on the
owners of the plots, by `SCityTiebreak`, so it went stale too: `save-determinism.md` 2k, mended there). VP64's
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

**34.11 Taken as beta 10's DLL pin batch 1, with 5397's Wine click fix (ticket 5603, 2026-12-15) [C for the branches;
L for the runs, as marked].** Evidence and scripts `server/evidence/5603/` (5599's form, section 36; runbook, the 5603
paragraph). Own `--shared` clone `C:/c5-64bit-work/5603/fork` (`clone_5603.sh`, handle identity). Upstream #13875 still
open at 08:3x EST, head `46c701d22` unchanged (patch id `f46f088d`). Not for beta 9 (cut 18:00 EST). #13874 (section 35)
not taken (no confirmed benefit, D358). Scope v2 (MC, 10:5x EST): the batch also takes 5397's Wine-only click fix
(section 20, upstream #13825 inside #13828, Alpakinator, for fork #92) on top of #13875.
- x64 (`pick_5603.sh` / `pick.log`, then `pick_click_5603.sh` / `pick-click.log`): `x64-0.1b10a-pins` = `0ad1ec653`
  (x64-0.1b9c-pins) + this section's two take commits picked in order without -x (#13875 `6f03f36e7`, author John Chen
  and date kept, patch id `f46f088d` = upstream's, changed lines byte for byte; its numbers commit `067cc33c3`, 32 `#line`
  lines of CvTacticalAI.cpp OK; the tree at `067cc33c3` equals `git merge-tree` of `0ad1ec653` and `81cbe3793`) + section
  20's `take/upstream-13828-click-x64` two commits (the take `212cd1f41`, author Alpakinator and date kept, patch id
  `f1b6cf06` = 5397's take; its SMALLHEAP numbers commit `1ce8dcba5`). That branch sits on `22a12e2bc`, an ancestor of
  the pin; the `-x64-u` branch the MC named sits on arm U-h2 `c105cee2b`, which is not, and its take commit `f2ea6f560`
  has the same patch id and the same changed lines. CvGlobals.cpp is not changed between `22a12e2bc` and `067cc33c3`, so
  the head's CvGlobals.cpp is the take branch's file byte for byte, with 5397's checked `#line` numbers (8174/8175);
  `smallheap_line_check.py` OK at the head (2 `#line` lines) and FAILS on the take commit alone (the negative control);
  `line_check_0986.py` CvGlobals.cpp OK. linecheck55 was not run: it takes arm U as base, and no U head exists for this
  pin (section 20). Head `1ce8dcba57375f898b9256f7b5fef32ef35ee701` (Release-5.5-172-g1ce8dcba57, fingerprint
  `0a1fd845...` 508 files, from git and from a git archive copy, `srccopy.log`).
- i0: `take/upstream-13875-i0-551` = `fb63ac22c` + upstream's `46c701d22` (no `#line` lines on the i0 pin):
  `d134a64f46a43b02b5264fb70f345f0e42142e27`; `i0-0.1b10a-pins` = that + `take/upstream-13828-click-i0`'s `e9d81d6c7`
  picked as `99c9aad42e47feae66027fbec647e2c858103381` (patch id `1218031e` = 5397's; CvGlobals.cpp unchanged from
  `f8326e6d8` to `d134a64f4`, so it is the take branch's file) (Release-5.5-120-g99c9aad42e, fingerprint `be51d6e2...`
  486 files).
- 5.4.8: the #13875 pick applies cleanly on the 5.4.8 hotfix pins (no `#line` lines in CvTacticalAI.cpp there):
  `take/upstream-13875-x64-548` `a7692a04e` on `d8c97f749`, `take/upstream-13875-i0-548` `830bdab64` on `26c251e5d`; no
  5.4.8 pin move (an AI behaviour change, not a crash fix: D410; the MC's call). The click fix has no 5.4.8 take here.
- What the pin feeds [C]: `deps/dll.lock`, `deps/i0.lock` moved. Purity (`purity_5603.sh`, `purity.log`): derive at
  `1ce8dcba5` 170 kept, 0 dropped; `AUDITED_AT` moved; re-baselined, `cmp_baselines` against `0ad1ec653`'s baseline 170
  identical, 15 with moved lines (citations in CvGlobals.cpp after the new block; at `067cc33c3` alone: 0 moved);
  `gen_pure_list --check` OK; `test_purity_drops` 19 passed (5.5), 18 + 1 skipped (5.4.8). The i0 `-ia` patch:
  `ia-fb63ac22c.patch` applies unchanged on `99c9aad42` (1 of 1, 26 files; its one CvGlobals.cpp hunk still applies)
  and on `d134a64f4`; copied as `tools/release/ia/ia-99c9aad42.patch` (same bytes, `16aab7c0...`) with its README row;
  picked by pin (`iapatch.log`).
- Save format (D239): no saved field (34.2; section 20: the click fix reads and writes no game object).
- Light builds, run 1 [L, 2026-12-15 08:38-09:13 EST, below normal, one at a time through quietlock run, `--jobs 4`,
  `fast_5603.sh`, `fast.log`], before scope v2: x64 fast of `067cc33c3` `5e21cf9f...` 13,937,152 B (0 errors, 0
  unresolved, narrowing 796, baseline 809, **0 new**); x64 fast of `take/upstream-13875-x64-548` `4edd0302...` 23,552,512
  B (5.4.8, 0.1b stubs; narrowing 794, **0 new**); i0 debug of `d134a64f4` `68330299...` 19,919,872 B; i0 debug of
  `830bdab64` `cd75be14...` 26,644,480 B; DB import coverage on the `067cc33c3` DLL 3 passed. A fast build of the old pin
  from a plain copy with `--unlocked` is refused by build.py (`--unlocked` needs a git checkout): use a detached worktree.
- Light builds, run 2 [L, 2026-12-15 10:46-10:53 EST, same form], the v2 heads: x64 fast of `1ce8dcba5` `62d5801e...`
  13,939,712 B (0 errors, 0 unresolved, narrowing 796, **0 new**; the click fix adds 2,560 B against `067cc33c3`'s DLL);
  x64 fast of the old pin `0ad1ec653` (the new-game control, detached worktree) `6bf13e0c...` 13,937,152 B (0 new);
  i0 debug of `99c9aad42` `5527d0d6...` 19,923,968 B; DB import coverage on the head's fast DLL 3 passed; `proxy/model`
  (`regen_model --write`, `model-report.txt`) EQUAL, only the commit and scan stamps moved.
- Identity expectation (for SLOT 1): the HUGE_0350 load on the head byte-identical to 5598's t75 load (34.7: summary
  `0f5b879d...`, body `107aacc2...`), since #13876's part acts only in a new game and the click fix starts no thread and
  reads no game state on Windows (section 20's Windows check); the old pin's load equal to 5599's record (`8b940145`).
  New game: any difference beyond two runs of one DLL is #13875's, none is the click fix's (Wine only).
- LTO place 1 [L, 0136 LTO START #44150, 2026-12-15 13:39-13:48 EST, `slot-lto1.log`]: pgo-instr of `1ce8dcba5`
  `409003c3...` (0 errors, 0 unresolved, narrowing 796, **0 new**; 298 s); i0 release of `99c9aad42`
  `0900261c570d937efdd00901332fa6d12920edcfa1bd7a23e5800fb342e36592` 12,167,168 B (link 168 s; PDB `fc705160...`; version
  string "Release-5.5-120-g99c9aad42e Clean"), laid out for the MC as `C:/c5-64bit-work/5603/layouts/i0ship-99c9aad4`
  (SHA256.txt, `sha256sum -c` OK) and named by `deps/i0.lock`'s `release` line.
- Identity [L, 0136 SLOT START #44156, 13:48-13:51 EST, headless `run_server.py`, fast DLLs, VP 5.5.1 data, copies of
  0986's pin server bin (server.exe `ee255619`); `ident_5603.sh`, `ident-cmp.log`, `ngcmp.log`, `ngfields.log`]:
  **load arm**: a HUGE_0350 copy 350 -> 358 on the head (fast `62d5801e`) gives `final-summary.txt` `0f5b879da802dbdf`
  and end body after the version string `107aacc2a96af685` (36,721,860 B): **byte-identical to 5598's run of #13875 on
  ee1082679** (34.7), so the batch adds nothing to #13875's play on a load (#13876's part acts only in a new game; the
  click fix starts no thread on Windows). The old pin's load (fast `6bf13e0c`) gives `8b940145` / `898f0bee`, identical
  to 5599's record: a live control of bin, data and save. Head against pin differs as 34.7 says (7 majors and 5
  city-states by turn 358; city-state 33 destroyed). 0 Lua errors; `CvAssert.log` only the two stock asserts (CvGame.cpp
  6135 and 6229 at this pin, the 6101/6195 of 34.7 moved by #13876's lines). **New-game arm**: continents-standard fixed
  seed 0 -> 50, three runs of the head, three of the old pin and two of `067cc33c3` (#13875 without the click fix; SLOT 2,
  #44160): every run's `final-summary.txt` `072c00b7` and `end.pregame.bin` `58269c99` (= 5599's), end bodies all
  17,927,821 B. At the byte level three bytes of pin-head pairs were outside the same-DLL noise; they are the high bytes
  of three `ff ff ff ff <u32> ff` fields that held 0x1d4 and 0x163 in two pin runs and 0 in the third pin run and in all
  head and `067cc33c3` runs (`ngfields.log`): run-to-run values (as 36.9), not the DLL's. With field-level noise
  (`ngcmp_5603.py`, +-3 bytes) pin and head differ only inside the noise. Same-DLL body differences: pin 140-156 bytes,
  head 122-480 (one run, nghead2, differs more from the other two), `067cc33c3` 130. So #13875 does not act in the first
  50 turns of this game, and the click fix changes nothing on Windows.
- PGO profile [L, D338 record, SLOT #44156, 13:51-13:53 EST, `train_5603.py`, `train.log`]: G 350->355 27 s, L 200->210
  32 s, S 0->50 12 s, all passed, 0 Lua errors; `vp64-1ce8dcba5.profdata` SHA-256
  `9e623886b90072cc493a7f255439f72c04cac824e75a445e936cab3651e827c8`, 7,435,248 B, 30,178 functions (0ad1ec653's 30,174:
  the click fix adds the window-watch functions), LLVM 19.1.7; kept as `<pgo_dir>/vp64-1ce8dcba5.profdata`
  (`C:/c5-64bit-work/keep/pgo`), named in `deps/dll.lock` and `tools/x64-dll/pgo/pgo.lock` (`pgo5603.py lock`,
  `dll-lock-profile.txt`). The release that ships this pin attaches this file and its hash (D338).
- Release-pgo [L, 0136 LTO START #44158, 13:53-13:58 EST, `slot-lto2.log`]: DLL
  `6cf1a5de3a67624e5e4d2915fcbf569b148ccf59b911c7a23e0a04bce59084eb`, 0 errors, 0 unresolved, narrowing 796 (**0 new**),
  unmatched 0 of 30,178 functions, every PGO diagnostic 0, link 232 s, peak 9.6 GB private.
- D24 [L, workstation, headless, 0136 SLOT START #44160, `run_d10.py --games tiny,standard --allow-subset --jobs 1`,
  2026-12-15 14:00-14:16 EST]: x64 release-pgo `6cf1a5de...` of `1ce8dcba5` in server.exe `ee255619` against the i0 release
  `0900261c...` of `99c9aad42`, VP 5.5.1 data: **PASS**, parts 1-3, tiny and standard (956 s, 0 `refused` lines;
  `server/evidence/5603/d24-551-report.txt`). Huge not run (subset, as 5595 and 5599). The batch's save compatibility
  proof (D239). Pin tests (`test_pin_defaults`, `test_hi_coverage`, `test_vp_release`): 57 passed, 13 skipped.
- Pushed: the three take branches 10:47-10:48 EST after their builds; `x64-0.1b10a-pins` and `i0-0.1b10a-pins` 14:17 EST
  after D24 (both privacy checks clean; `push.log`). For the MC at the merge: lay out
  `C:/c5-64bit-work/5603/layouts/i0ship-99c9aad4` into `<pins_dir>/dlls/` (named by `deps/i0.lock`'s `release` line).
  When upstream merges #13875 or #13828 and a pin moves onto it, drop the matching take (section 20's rule for #13828:
  compare its head with `221df818e` first). Not verified: the click fix under Wine (section 20: no Wine on our machines);
  a live game with the EXE; the huge D24; a turn-time baseline on the new pin; the `-ia` DLL of `99c9aad42` (the release
  take builds it); the 5.4.8 takes were built, not played.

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
term needs a player (its `GetClosestCityDistanceInPlots` read refreshes the plots map, a function of the cities and, at equal distance, of the plots' owners; "of the cities only" until
2026-12-20, corrected by 5871, `save-determinism.md` 2k).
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

## 39. K76's fix (the Game.GetGreatWork* Lua bindings refuse an index outside [0, N)) on beta 9's VP 5.5.1 pins as pin batch 0.1b9d (ticket 5569, 2026-12-15)

Not an upstream pull request: VP64's own fix of crash row K76 (ticket 5504, upstream report #13835, fork #84; section
in `research/06-tooling-and-workflows/known-crash-causes.md`), taken into beta 9 by the MC's word (#44260 on 0136, D223:
a crash cause with a known fix is fixed before a build reaches players). Evidence and scripts:
`server/evidence/5569/pins/` (5599's and 5603's form; the runbook's 5599 paragraph).

**39.1 The fix [C, `read_5569p.sh`, `read.log`].** VP64 branch `x64-5504-greatwork-index-guard`, two commits on
`623567bc1`, both by the handle (2026-12-11): `95864b4b7` "Lua: refuse a negative great work index in the
Game.GetGreatWork* bindings" (patch id `de3b5516`) and `a39048dbb` "Lua: log only negative great work indices" (patch id
`08639ce6`). One file, `Lua/CvLuaGame.cpp`, +38 -11: a static `IsLuaGreatWorkIndex(L, iIndex, szFunction)` and the 11
bindings (Tooltip, Name, Type, Class, Artist, Era, EraAbbreviation, EraShort, Creator, Controller,
CurrentThemingBonus) call it instead of `iIndex < GetNumGreatWorks()`; outside [0, N) a binding makes no call and returns
nothing (nil to Lua), as it already did past the end; the first 20 negative indices are logged to `CustomMods.log` with
the Lua caller's position. **The i0 line carries the same unguarded bindings**: `Lua/CvLuaGame.cpp` is the same blob
`93fc6e32c` at the fix base `623567bc1`, the x64 pin `0ad1ec653` and the i0 pin `fb63ac22c` (4,353 lines, no `#line`, no
CRLF), so the fix goes on both lines; `merge-tree` of the two commits onto each pin is clean.

**39.2 Branches [C, `clone_5569p.sh`, `pick_5569p.sh`, `pick.log`, `privacy.log`, `push.log`].** Own `--shared` clone
`C:/c5-64bit-work/5569/pins/fork` (handle identity, `fork_identity.py set`). `git cherry-pick 95864b4b7 a39048dbb` without
`-x` onto each pin in a worktree of the clone: both picks clean on both lines, each pick's patch id = its source's
(`de3b5516`, `08639ce6`), one file changed, the head's `CvLuaGame.cpp` = `a39048dbb`'s file byte for byte (blob
`d24da8f61`) on both lines, author and author date kept, committer the handle, no cherry-pick line (D95). **No `#line`
commit is needed**: the only touched file has no `#line` at pin or head (`line_check_0986.py` OK at both; the pick
shifts no `__LINE__` in another file). Privacy check clean (no local path, machine name, LAN address, e-mail, internal id
or owner name in the new commits; `fork_identity.py check --remote vp64` clean); pushed as NEW branches 2026-12-15 18:40
EST, after the light builds.

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `x64-0.1b9d-pins` | x64-0.1b9c-pins `0ad1ec653` | `cd49e5a203c4021648fe344084e3f0b0740e802e` (Release-5.5-170-gcd49e5a203; picks `da71ecc2b`, `cd49e5a20`; fingerprint `965bd0ba...0548` 508 files) |
| `i0-0.1b9d-pins` | i0-0.1b9c-pins `fb63ac22c` | `9c47a68cc8145ae9b5bca65be964bd2abf5f46d6` (Release-5.5-120-g9c47a68cc8; picks `399852013`, `9c47a68cc`; fingerprint `b859e82d...7549` 486 files) |

**39.3 Save format (D239) [C].** The fix changes what eleven Lua bindings return for an index outside [0, N) and adds a
log line; no field is added to or read from a save (`CvGameCulture` and every `Serialize` untouched). Saves are unchanged
in form; builds of one VP version stay save compatible.

**39.4 What the pin feeds [C/L, 2026-12-15 18:2x-18:4x EST].** (a) `deps/dll.lock`, `deps/i0.lock` moved to the 0.1b9d
heads (fingerprints from git and from a git archive copy equal, `srccopy.log`). (b) Purity (`purity_5569p.sh`,
`purity.log`): derive at cd49e5a20 170 kept, 0 dropped; `AUDITED_AT` moved; re-baselined, `cmp_baselines` 170 identical,
0 with moved lines; `gen_pure_list --check` OK; `test_purity_drops` 19 passed (5.5), 18 + 1 skipped (5.4.8). (c) The i0
`-ia` patch: `ia-fb63ac22c.patch` applies unchanged on `9c47a68cc` (1 of 1, 26 files); copied as
`tools/release/ia/ia-9c47a68cc.patch` (same bytes, SHA-256 `16aab7c0...`) with its README row; `iapatch.py --commit
9c47a68cc...` picks it by pin (`iapatch.log`). (d) `proxy/model` (`regen_model --write`, `model-report.txt`): **DIFFERENT
(82), as the fix requires**: in `lua.json` and `model.json` the eleven `Game.GetGreatWork*` methods' call lists name the
new free function `IsLuaGreatWorkIndex` (rule `free_function_by_name[I]`) instead of `CvGameCulture::GetNumGreatWorks`
and their `access_rule` lists it among the getters; 87 method line numbers below line 3412 of `CvLuaGame.cpp` moved by
+27; `interfaces.json`, `slot-proof.json`, `policy-table.tsv` and the generated runtime EQUAL. So the proxy's classes and
generated code are unchanged; the model was written. (Unlike 5599 and 5603, whose model was EQUAL: their changes were
outside the Lua bindings.) (e) The DB import coverage test on the head's fast DLL: 3 passed.

**39.5 Light builds [L, 0136 GAP START #44299, 2026-12-15 18:34-18:39 EST, workstation, below normal, one at a time
through quietlock run, `--jobs 4`, `fast_5569p.sh`, `fast.log`].**

| Build | Result |
|---|---|
| x64 fast of the head `cd49e5a20` (locked, plain copy, 5.5 stubs, `C5_RELEASE=Release-5.5.1`) | exit 0, 0 errors, 0 unresolved, narrowing 796 (baseline 809, **0 new**), DLL `b645c285...` 13,938,176 B, compile 99 s |
| i0 debug of `9c47a68cc` (`build_x86.sh`) | exit 0, DLL `0a9c504f...` 19,920,896 B, 44 s |

**39.6 LTO place 1 [L, 0136 LTO START #44304, 2026-12-15 18:41-18:50 EST, `slot-lto1.log`].** pgo-instr of `cd49e5a20`
`eb28be02...` 31,932,416 B (0 errors, 0 unresolved, narrowing 796, **0 new**; 310 s); i0 release of `9c47a68cc`
`115de941022e2dd4a9d40067db4229cff6a5b48b2dc2c5301655e4d344f8695f` 12,166,144 B (link 191 s; PDB `23da70a0...`; version
string "Release-5.5-120-g9c47a68cc8 Clean"), laid out as `<pins_dir>/dlls/i0ship-9c47a68c` (SHA256.txt, `sha256sum -c`
OK; 18:51 EST) and named by `deps/i0.lock`'s `release` line (fb63ac22c's kept as `release-fb63ac22`).
`test_pin_defaults`, `test_hi_coverage`, `test_vp_release` and `test_iapatch` then 78 passed, 13 skipped (`pintests.log`).

**39.7 Identity [L, 0136 SLOT START #44325, 2026-12-15 18:51-18:54 EST, headless `run_server.py`, fast DLLs, VP 5.5.1
data, copies of 0986's pin server bin (server.exe `ee255619`); `ident_5569p.sh`, `ident-cmp.log`].** Control: 0ad1ec653's
fast DLL `6bf13e0c` (5603's build, used by hash).
- **Load arm**: a copy of HUGE_0350 (SHA-256 `87fbdfec...`) 350 -> 358: head (`b645c285`) and pin both give
  `final-summary.txt` `8b940145` and end body after the version string `898f0bee` (36,735,158 B) = 0.1b9c's recorded load
  (36.9, 5603's live control): **IDENTICAL**; `end.pregame.bin` equal too (same copy path); 0 Lua errors; `CvAssert.log`
  the pin's two stock asserts on both.
- **New-game arm**: `continents-standard-fixed-seed.json` 0 -> 50, twice per DLL: summary `072c00b7` and pregame
  `58269c99` on all four (= 5603's record); end bodies the same length (17,927,821 B), and every byte where pin and head
  differ (140 and 129) lies inside the run-to-run differences of two runs of the same DLL (132 and 138 bytes)
  (`ngcmp_5569p.py`): **identical up to run-to-run noise**. As expected: no headless script passes a great-work index
  outside the range, so the guard never acts.

**39.8 PGO profile [L, D338 record, the same SLOT #44325, 18:54-18:55 EST].** `train_5569p.py` (5603's form), copies of
0771's saves, VP 5.5.1 data, pgo-instr DLL `eb28be02...`: G `VP55-HUGE_0350-B` 350->355 27 s, L `HI-0771-LC21B55-T200`
200->210 32 s, S continents-standard fixed seed 0->50 14 s, all passed, 0 Lua errors (`train.log`). Profile
`vp64-cd49e5a20.profdata` SHA-256 `175a98555a5985574714b1294d168afcbca87117dc9849b95091c4ccb38aea3e`, 7,434,752 B, 30,175
functions (0ad1ec653's: 30,174; +1 = the new static `IsLuaGreatWorkIndex` [I]), LLVM 19.1.7; kept as
`<pgo_dir>/vp64-cd49e5a20.profdata` (`C:/c5-64bit-work/keep/pgo`), named in `deps/dll.lock` and
`tools/x64-dll/pgo/pgo.lock` (`pgo5569p.py lock`, `dll-lock-profile.txt`). The release that ships this pin attaches this
file and its hash (D338). Lock commit `33d1bd37b` on `w-5569p` (the cut `2f40f079f` + this commit), pushed 18:57 EST.

**39.9 Release-pgo link [L, 0136 LTO START #44338, 2026-12-15 18:57-19:01 EST, `slot-lto2.log`].** `cd49e5a20` with
`vp64-cd49e5a20.profdata` (plain source copy, fingerprint matched): DLL
`7314aa87f05ef6d412dfedc2478181be11ef516ee6570f95ade08d0d6553f2bc` 17,240,064 B (PDB `0e6120c0...`), 0 errors, 0
unresolved, narrowing 796 (**0 new**), unmatched 0 of 30,175 functions (threshold 1 %), every PGO diagnostic 0, 295 s.

**39.10 D24 [L, workstation, headless, 0136 SLOT #44342, `run_d10.py --games tiny,standard --allow-subset --jobs 1`,
2026-12-15 19:02-19:18 EST].** x64 release-pgo `7314aa87...` of `cd49e5a20` in server.exe `ee255619` against the i0
release `115de941...` of `9c47a68cc`, VP 5.5.1 data: **PASS**, parts 1-3, tiny and standard (956 s, 0 `refused` lines;
`server/evidence/5569/pins/d24-551-report.txt`; run_d10 read the locks as x64-0.1b9d-pins / i0-0.1b9d-pins). The huge game
was not run (subset, as 5599 and 5603). The fix adds no saved field (39.3): this is the batch's save compatibility proof
(D239). `deps/i0.lock`'s `verified` line names this run (fb63ac22c's kept as `verified-fb63ac22`).

**39.11 Pushed, and what is left.** The pin branches pushed 2026-12-15 18:40 EST (after the light builds; the batch has
no separate take branches: the source branch `x64-5504-greatwork-index-guard` was already on VP64). Lock commit
`33d1bd37b` on `w-5569p` (the cut + one commit) for the beta 9 take (impl-5569a), pushed 18:57; evidence on the same branch.
`i0ship-9c47a68c` laid out in `<pins_dir>/dlls` by this ticket (SHA256.txt; `i0ship-fb63ac22` and 5603's
`i0ship-99c9aad4` untouched). Beta 10's pins (`x64-0.1b10a-pins` 1ce8dcba5, `i0-0.1b10a-pins` 99c9aad42) lack the two
commits; the MC files them for beta 10's next pin batch (the same picks apply: the file is the same blob there too [I:
not checked on 1ce8dcba5]). Not verified: a live game where a script passes -1 on this pin (5504's headless 43-civ probe
showed the fix on its own m43 build, 2026-12-11); the huge D24; the `-ia` DLL of `9c47a68cc` (the release take builds
it); a turn-time baseline on the new pin (the fix adds one compare per binding call and no work per turn [C]).

## 41. TA11 (P3's tactical candidate reuse, `VP64_SPEED_P3_TA11`) removed from the x64 line (ticket 5627, 2026-12-18)

Not a take: a removal of our own code, so that upstream changes of the tactical scoring need not be kept in step with
it (fork issue #96). Why TA11 goes: off by default, and measured slower (G +1.34 %, L +2.46 %,
`research/08-performance/speedup-p3-tactical.md` 7.9). Evidence: `server/evidence/5627/`.

- **Commit** `[C]`: VP64 branch `x64-0.1b10a-retire-ta11`, `af3e0f51f` on the x64 pin `1ce8dcba5` (patch id a0350368),
  pushed 2026-12-18 03:05 EST; 4 files, 6 lines added, 546 removed: `CvTacticalAI.cpp` (store, recorder, replay, the hooks in
  the scoring and lookup functions, the resets at the pool reset and at the two lock hand-overs, the counters
  `P3_TA11C/K/S` and the key and list hashes only they used), `CvTacticalAI.h` (three friend declarations),
  `VP64SpeedP3.h` (the defines, the `_REC` switch and the `#error`), `VP64SpeedVerify.h` (the info line). The 32-bit (i0)
  line never had P3. `VP64_SPEED_P3_TA11` on a command line now does nothing.
- **What stays**: every other P3 item, and DG8's count under `VP64_SPEED_P3_COUNT`.
- **No behaviour change** `[C, preprocessor]`: `ppcmp_5627.py` runs `clang-cl /E` with `build.py`'s release flags and
  marker defines on both trees. Product defines, 5 translation units: the same text in the same files (CvTacticalAI.cpp
  165,154 lines); the line numbers are equal too, except inside `VP64SpeedP3.h`, whose comment and define part is shorter
  (31 lines move; nothing there uses `__LINE__`). Same result for 43 civilisations, P3 off (line numbers equal
  everywhere), TA17, STATS, VERIFY + DIAG, SPOIL and SPOIL_EVERY. Controls that must differ do: with `_TA11` or `_COUNT`
  only TA11's lines go (`ppcmp.txt`).
- **`#line`** `[C]`: the 10 `#line` lines after TA11's recorder blocks and the one after its counting hook went with
  their blocks in `CvTacticalAI.cpp` (32 to 21), and 3 in `CvTacticalAI.h` (12 to 9); `line_check_0986.py` OK on both. On
  `VP64SpeedVerify.h` that tool reports the same 5 chained `#line` lines as wrong at the pin and at the commit: a limit of
  the tool (the file chains several `#line` lines in a row), not touched here.
- **Builds and runs**: none by this ticket. The commit is picked as `5e3ed4743` on `x64-0.1b10b-pins` (pin batch 2,
  ticket 5652, section 42), whose fast and release-pgo builds, identity runs and D24 cover it.

## 42. Beta 10's DLL pin batch 2: K76's fix on both lines, #13831 on the i0 line, #13885, and TA11 removed (ticket 5652, 2026-12-18)

Evidence and scripts: `server/evidence/5652/` (5603's and 5569p's form; the runbook's pin batch paragraphs). Why: beta
10's pins of 5603 lacked crash row K76's fix (D223: a known crash fix rides every build), and the i0 line lacked upstream
#13831, which made beta 9's 43-civ x64/x86 pair diverge at turn 297 (`stl-drift-sites.md` 13). Riding along: 5631's take
of #13885 (`upstream-take-13885.md`) and 5627's removal of TA11 (`speedup-p3-tactical.md` 7.9). Fork PR #95 (5620) was
not ready and waits for the next pin change.

**42.1 Branches [C, `clone_5652.sh`, `pick_5652.sh`, `pick.log`].** Own `--shared` clone, handle identity (D329). Picked in
this order without `-x` (authors and author dates kept, no cherry-pick line, D95); no pick conflicted, every pick's patch
id = its source's, and none of the sources' patch ids was among the old pin's commits over `Release-5.5`:

| Commit on x64 | Commit on i0 | Source | Change |
|---|---|---|---|
| `cc21aa973`, `178481d19` | `8dfd8a347`, `c70f3d26b` | 5504's `95864b4b7`, `a39048dbb` (patch ids `de3b5516`, `08639ce6`) | K76: the eleven `Game.GetGreatWork*` bindings refuse an index outside [0, N); `Lua/CvLuaGame.cpp` = `a39048dbb`'s file byte for byte on both lines |
| (there since 5562, `c87789305`) | `6a3d0352b` | 5647's `bc0e22537` (`8e8a20a9`, JohnsterID) | upstream #13831: a pact renewal checks the pact limit |
| `9c6bd40ea` | `ef8e8971d` | 5631's `ef985271d`, `c31bda0eb` (`54e4d403`, John Chen) | upstream #13885: no read of the emptied citadel queue |
| `5e3ed4743` | (no P3 code on i0) | 5627's `af3e0f51f` (`a0350368`) | TA11 and `VP64_SPEED_P3_TA11` removed (+6 -546; off in every build) |

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `x64-0.1b10b-pins` | x64-0.1b10a-pins `1ce8dcba5` | `5e3ed474352c5f54862ea7f05caa497476cf6f84` (Release-5.5-176-g5e3ed47435; fingerprint `b10af178...e1ad` 508 files; tree `816cbad7` = `git merge-tree` of `9c6bd40ea` and `af3e0f51f`) |
| `i0-0.1b10b-pins` | i0-0.1b10a-pins `99c9aad42` | `ef8e8971da98fd075cf4f5654bdcb5073610c047` (Release-5.5-124-gef8e8971da; fingerprint `11d2a1cd...682d` 486 files) |

`line_check_0986.py` is OK at pin and head on every touched file but `VP64SpeedVerify.h`, where it reports the same 5
lines at both (that file chains `#line` lines the tool does not model; 5627 changed none of them).

**42.2 The two lines against each other [C, `lines_5652.py`, `lines.log`; the check `stl-drift-sites.md` 13.6 asks for].**
By patch id or subject over `Release-5.5`: 50 of the x64 head's 172 commits have no i0 twin: 40 speed packages and their
`#line` commits, 3 of the port, 4 of the deferred AI diplomacy, TA11's removal, #13679 (per-thread trade path cache; i0
has no such thread) and #13776's `Unit.IsNone` hunk (a Lua binding). The i0 head has 3 without an x64 twin, all in the
32-bit crash handler (#13754, #13799, #13680). So no change of game rules or AI is on one line only.

**42.3 Save format (D239) [C].** No field is added to or read from a save: K76's guard is in Lua bindings, #13831 in
`CvDeal`'s trade checks, #13885 in a local loop, TA11 was compiled out. Builds of one VP version stay save compatible.

**42.4 What the pin feeds.** (a) `deps/dll.lock`, `deps/i0.lock` moved (fingerprints from git and from an archive copy
equal, `srccopy.log`). (b) Purity (`purity.log`): derive at the head 170 kept, 0 dropped; re-baselined; 169 of 170 rows
identical. One, `ICvUnit1::GetFacingDirection`, names a callee `Key` that had 4 definitions by that name and now has 3:
the one removed is TA11's own static `VP64P3Ta11::Key`, the three left are unchanged, and the derivation keeps the row (its "subset"
rule). (c) The i0 `-ia` patch: `ia-99c9aad42.patch` applies unchanged (1 of 1, 26 files), copied as
`tools/release/ia/ia-ef8e8971d.patch` (`iapatch.log`). (d) The proxy model
regenerated (`model-report.txt`, `modeldiff.log`): interfaces, slot proof, policy table and generated runtime equal; of
3490 Lua bindings exactly K76's eleven change their call list and access rule (`IsLuaGreatWorkIndex` added), 87 change
only or also their line number. (e) The database import coverage test passes (3 passed).

**42.5 Builds [L, workstation, below normal, one at a time through quietlock run, 2026-12-18, places of the MC's DESK HOLD
order #46832: GAP START #46878 03:14-03:19, LTO #46896 03:20-03:33, SLOT #46924 03:33-03:38, LTO #46957 03:39-03:52 EST].**
0 errors, 0 unresolved symbols, narrowing 796 sites (baseline 809, **0 new**) on every x64 build.

| Build | Result |
|---|---|
| x64 fast of the head `5e3ed4743` | DLL `cd427f72...` 13,940,224 B, 75 s (the first compile of TA11's removal) |
| x64 fast of the old pin `1ce8dcba5` (the identity control) | DLL `d686b829...` 13,939,712 B, 80 s |
| i0 debug of `ef8e8971d` | DLL `47842460...` 19,923,968 B, 30 s |
| x64 pgo-instr of the head | DLL `de9d8fc6...`, 316 s |
| i0 release of `ef8e8971d` | `a24b4b8f571684a334be4b8c7297bb07fe28ece6d398395b228d60877692464e` 12,168,192 B, "Release-5.5-124-gef8e8971da Clean", 222 s; laid out as `<pins_dir>/dlls/i0ship-ef8e8971` |
| i0 release, 43 civilizations (git archive copy, `prep_src.py`) | `183254097e2787a9aa096f8cb2168908d5d2f473e6e17e09a8c689894bb05819` 12,134,912 B, "Release-5.5-124-gef8e8971da+m43 Copy", 219 s; laid out as `<pins_dir>/dlls/i0ship-ef8e8971-m43` |
| x64 release-pgo of the head with the new profile | `69e7688b6fcde58462014ed83b3c46462c1f3d9c39fc7231647af132662dd341` 17,257,984 B (PDB `70e900f6...`), 391 s; unmatched 0 of 30,179 functions, every PGO diagnostic 0 |
| x64 release-pgo, 43 civilizations, the same profile | `f3e8fd9629cc0e25d3e1ae8a206b699a9d9b44a8d5598c3a1acded5606390604` 17,357,312 B (PDB `7fe731f1...`), 367 s; unmatched 16 of 30,179 (0.053 %, threshold 1 %: 8 hash mismatches, 8 missing; the profile is trained on the 22-civ build; the 0.1b9h1 43-civ build of `cd49e5a20` had the same 16) |

**42.6 Identity [L, SLOT #46924, headless `run_server.py`, fast DLLs, VP 5.5.1 data, server.exe `01a5ccaf` (5686's);
`ident_5652.sh`, `ident-cmp.log`].** Control: the old pin's fast DLL, run in the same place.
- **Load arm**: a copy of HUGE_0350 (`87fbdfec...`) 350 -> 358: head and old pin both give `final-summary.txt` `0f5b879d`
  and end body after the version string `107aacc2` (36,721,860 B) = 5603's recorded load of `1ce8dcba5`: **IDENTICAL**;
  `end.pregame.bin` equal; 0 Lua errors; the same two stock asserts on both.
- **New-game arm**: `continents-standard-fixed-seed.json` 0 -> 50, twice per DLL: summary `072c00b7`, pregame `58269c99`
  on all four (= 5603's record); end bodies the same length (17,927,821 B), and no byte differs between pin and head
  outside the bytes that differ between two runs of one DLL (`ngcmp_5652.py`; 133 and 112 bytes differ pin to head, 160
  and 134 within one DLL): **identical up to run-to-run noise**.
- What this does not show: neither game passes a great-work index outside the range, so K76's guard never acts here;
  #13831 changes the i0 line only, and its effect is the subject of the l30 pair (42.9).

**42.7 PGO profile [L, D338 record, SLOT #46924, 03:36-03:38 EST].** `train_5652.py` (5603's form), copies of 0771's
saves, VP 5.5.1 data, the pgo-instr DLL above: G `VP55-HUGE_0350-B` 350->355, L `HI-0771-LC21B55-T200` 200->210, S
continents-standard fixed seed 0->50, all passed, 0 Lua errors, 83 s in all. `vp64-5e3ed4743.profdata` SHA-256
`489e012df2f37c1363049fb5fe584315fd4d8908ced7d38ba6b8ca22aecaae53`, 7,435,616 B, 30,179 functions (`1ce8dcba5`'s: 30,178;
+1 as on 0.1b9d, the new static `IsLuaGreatWorkIndex` [I]; TA11's functions were never compiled in), LLVM 19.1.7; kept as
`<pgo_dir>/vp64-5e3ed4743.profdata`, named in `deps/dll.lock` and `pgo.lock`. The release that ships this pin attaches
this file and its hash (D338).

**42.8 D24 [L, laptop testbed, headless, job `20261218-041515-03cd`, MC-B's grant #47022, `tjob5652.py d24` (`run_d10.py
--games tiny,standard --allow-subset --jobs 1`), 2026-12-18 04:20-04:37 EST].** x64 release-pgo `69e7688b...` of `5e3ed4743` in
server.exe `01a5ccaf` against the i0 release `a24b4b8f...` of `ef8e8971d`, VP 5.5.1 data: **PASS**, parts 1-3 (writer,
behaviour, cross-load), tiny and standard (1014 s; `d24-551-report.txt`). The huge game was not run (subset, as 5599, 5603 and
5569p). This is the batch's save compatibility proof (D239).

**42.9 The l30 43-civ pair: IDENTICAL [L, the same laptop job, `tjob5652.py l30`, 04:37-05:42 EST; `l30-compare.txt`,
`l30-runs.txt`].** The whole game `continents-large-30majors-fixed-seed.json` (30 majors, Large, VP 5.5.1 data, both hosts
headless one after the other, `longgames.py`): x64 release-pgo m43 `f3e8fd96...` against the i0 release m43 `18325409...`.
Both end at turn 378 with a Science victory, 0 Lua errors; statscmp: 17 tables, 3,563,791 rows, **all the same**. On
beta 9's pins this pair parted at turn 297 because the i0 line lacked #13831 (`stl-drift-sites.md` 13). That the change
acts in this game is not shown: beta 10's game is another one (beta 9's ended at turn 350). Wall 1380 s (x64) and 2495 s
(x86). Memory, the first record of the x86 host's peak with 43 civilizations: x86 working set 280 MB, private 322 MB; x64
226 MB and 346 MB; free commit on the laptop 21.7 GB before and after.

**42.10 Pushed, and what is left.** Both pin branches pushed to VP64 2026-12-18 03:41 EST after the privacy check (`push.log`;
existing branches and tags untouched, no pull request, nothing to upstream, D344). Release deps for later work:
`F:/c5-64bit-work/keep/pin-5e3ed4743-release-pgo` and `pin-5e3ed4743-m43-release-pgo` (runbook 1.1). TA11's last two
mentions in `tools/x64-dll` (a comment in `build.py` and one in `tests/test_marker_defines.py`) are gone; that test's
assertion that no marker row names TA11 stays. Not done here: `tools/release/series/carry.tsv` still lists `1ce8dcba5`'s 172
commits (the four of 42.1 are to be added by whoever rebuilds the series). Not verified: a live game with the EXE, the huge
D24, the `-ia` DLL of `ef8e8971d` (the release take builds it), a turn-time baseline on the new pin.

## 43. Beta 10's DLL pin batch 3: the trade and notification fields initialised, and the version scripts (ticket 5757, 2026-12-18)

Evidence and scripts: `server/evidence/5757/` (5652's set, with a clone that does not read the owner's). Why: two commits
of ours waited as bundles: 5754's fix (two saves of one new game differed in memory that was never set,
`save-determinism.md` 2b) and 5748's (the DLL's own version scripts took the nearest tag of any name, `release-builds.md` 31.3).

**43.1 Branches [C, `clone_5757.sh`, `pick_5757.sh`, `pick.log`].** No conflict, no file in common; every patch id = its source's
and none was on the old pin; `line_check_0986.py` OK on both C++ files. Without their `#line` lines the two lines' changes are the same.

| Commit on x64 | Commit on i0 | Source | Change |
|---|---|---|---|
| `e0dc5eefd` (itself) | `c416c58f0` (itself) | 5754 (patch ids `e681c80f`, `ca276df2`) | `CvGameTrade::Reset` sets the two difference tables, `Notification::Clear` the player and the extra data |
| `6c1b7f88c` (itself) | (no `#line` there) | 5754 (`f09a2781`) | the `#line` numbers of `CvTradeClasses.cpp` after it |
| `f3ecf56a4` | `3892d6efc` | 5748's `a9c8a448f`, `b2ea5f238` (`87c06c05`) | `git describe --match Release-*` in the two version scripts and the workflow |

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `x64-0.1b10c-pins` | x64-0.1b10b-pins `5e3ed4743` | `f3ecf56a4ccc9a852fba60c920f62a3540641d64` (Release-5.5-179-gf3ecf56a4c; fingerprint `f82d5f03...986f` 508 files) |
| `i0-0.1b10c-pins` | i0-0.1b10b-pins `ef8e8971d` | `3892d6efc3e64e4825ddaa568bb9be27c936cd1b` (Release-5.5-126-g3892d6efc3; fingerprint `6423a808...001f` 486 files) |

Pushed 2026-12-18 10:59-11:00 EST after the compile of both lines, the identity games and the privacy check (`push.log`); read back in
a fresh repository, heads and fingerprints = the locks', the earlier pin branches unmoved (`fresh.log`). No pull request, nothing upstream.

**43.2 Save format (D239) [C][L].** No field added or moved. An old save (the Release-5.5 reference save HUGE_0350) loads and plays on
x64 (43.4, 43.8) and on the i0 release (43.9, D24's huge game). **For games started on these pins the masks M2 and M3 of `tools/mp/oracles/savediff.py` can go** (named, not done).

**43.3 What the pin feeds.** Purity: 170 kept, 0 dropped, all 170 baseline rows identical (`purity.log`). Proxy model: EQUAL, only the
commit's name changes (`model-report.txt`). `-ia` patch: the same bytes as `ia-ef8e8971d.patch`, 1 of 1 apply (`iapatch.log`). Database import coverage: 3
passed. `carry.tsv`: three rows more, 179; `public-texts.tsv`: two lines; `test_branches.py` has the new counts.

**43.4 Play against the old pin [L, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`; GAP #47780 10:51-10:59 EST; `cmp.txt`].**
x64 fast `f1acedd0...` against the kept release-pgo DLL `69e7688b...` of `5e3ed4743`:
- A new Standard game, 200 turns: stats.db **IDENTICAL**, 16 tables, 387,196 rows (the old pin's play is 5754's `ctl-standard`).
- HUGE_0350, a copy, 350 -> 358: `final-summary.txt` `0f5b879d` on both = 5652's record; 0 Lua errors.
- A new Tiny game saved before turn 0, twice: 968 table ints and 6,600 slot ints all -1, the two save bodies equal byte for byte
  (but for the game id, the map GUID and the update counter).

**43.5 The version string [L].** The clone holds VP64's own tag `0.1b5h3`: plain `git describe` says `0.1b5h3-138-gf3ecf56a4c`; the x64 DLL built
from the git worktree says `Release-5.5-179-gf3ecf56a4c Clean` and the i0 DLL (through `update_commit_id.bat`)
`Release-5.5-126-g3892d6efc3 Clean` (`foreign_tag.log`, `fast.log`). No such tag is reachable from the i0 pin, so the i0 build
does not test the match; 5748's scratch repositories do. The sha has 10 digits because the clone sets `core.abbrev 10`; a small clone's git would write 9.

**43.6 Builds so far [L, workstation, below normal, one at a time through quietlock run].** 0 errors, 0 unresolved symbols, narrowing 796 sites
(baseline 809, **0 new**) on both x64 builds.

| Build | Result |
|---|---|
| x64 fast of `f3ecf56a4` | DLL `f1acedd0...` 13,940,224 B |
| i0 debug of `3892d6efc` | DLL `606fe39d...` 19,923,968 B |
| x64 pgo-instr of `f3ecf56a4` (LTO #47801, 11:04-11:16 EST) | DLL `9f6468b567edf70e5f039b7cf0c69c01215dbd5d9524da80bb4b712ed62a185d` 31,938,560 B, 276 s |
| i0 release of `3892d6efc` (the same place) | `bbc7757e832656ac56ff4f24b3e9538c0c043918e6d40764e1ba2f13e436ddbf` 12,168,192 B, 213 s; laid out as `<pins_dir>/dlls/i0ship-3892d6ef` |
| i0 release, 43 civilizations (the same place) | `663ac034375443e4d13a5a23d7bfdd6d95a007f45f1fcf10cfbb2c2ff7ce9af7` 12,134,912 B, 214 s; `<pins_dir>/dlls/i0ship-3892d6ef-m43` |
| x64 release-pgo of `f3ecf56a4` with the new profile (LTO #47953, 12:24-12:35 EST) | `4d9ff7cdb6f8e18b8cd34118c5c05efc0f093590d7c9809c84b397c02aca68bd` 17,332,736 B (PDB `0a72884e...`), 358 s; unmatched 0 of 30,179 functions, every PGO diagnostic 0 |
| x64 release-pgo, 43 civilizations, the same profile (the same place) | `57661edaf1fefd9e0704d5db77accccaddeb66d2969748bde6d2682a858f48b2` 17,433,088 B (PDB `365cb953...`), 335 s; unmatched 16 of 30,179 (0.053 %, threshold 1 %: 8 hash mismatches, 8 missing, as on every 43-civ build before) |

Version strings: `Release-5.5-179-gf3ecf56a4c Copy` and `Release-5.5-179-gf3ecf56a4c+m43 Copy`. Both DLLs are about 75 KB larger than `5e3ed4743`'s
(17,257,984 and 17,357,312 B): the profile now has counts for the functions that write a save, so they are compiled for speed `[I]`.
Kept whole: `F:/c5-64bit-work/keep/pin-f3ecf56a4-release-pgo` and `pin-f3ecf56a4-m43-release-pgo` (runbook 1.1).

**43.7 PGO profile, the first with the save window [L, D338 record, GAP #47943, 12:22-12:23 EST, 80 s; `train.log`].** `tools/x64-dll/pgo/train.py`
itself (5747's, default windows of 5.5.1), copies of 0771's saves, VP 5.5.1 data, the pgo-instr DLL `9f6468b5...`: G `VP55-HUGE_0350-B` 350->355, L
`HI-0771-LC21B55-T200` 200->210, S continents-standard fixed seed 0->50, W = G's save loaded and written twice. All passed, 0 Lua errors.
`vp64-f3ecf56a4.profdata` SHA-256 `60378a5a1f1743d43bb2ee9111d2d814100069cd1ffd4c5fd3feb926839efc7c`, 7,436,432 B, 30,179 functions (as `5e3ed4743`'s),
**65 of 70** save-visitor functions with counts (0 of 70 in every profile before 5747; 65 in its trial), LLVM 19.1.7. Kept as `<pgo_dir>/vp64-f3ecf56a4.profdata`, named in `deps/dll.lock`
and `pgo.lock`; the release that ships this pin attaches this file and its hash. Private details (`profile-privacy.log`): no path, user
or machine name in names or bytes, `profscan.py` no hit; `check_profile.py` exits 1 with the same two false findings as on `5e3ed4743`'s.

**43.8 The release-pgo DLL against the old pin [L, GAP #47976, 12:36-12:38 EST, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`; `cmp.txt`, last part].**
`4d9ff7cd...`, the DLL that ships, against the kept release-pgo DLL `69e7688b...` of `5e3ed4743`:
- The new Standard game, 200 turns: stats.db **IDENTICAL**, 16 tables, 387,196 rows.
- The old save HUGE_0350, a copy, 350 -> 358: `final-summary.txt` `0f5b879d` on both = the record; 0 Lua errors. The two end saves
  have the same length (body 36,721,916 B) and differ in two fields only (`savepair_5757.py`): 11 bytes, all inside the DLL's version string; and 193
  ints of free notification slots (M3), in one run of 5 KB, each -1 with the new DLL: 5754's fix, the autoplay observer's ring set up after
  the load (`save-determinism.md` 2b). The slots the new DLL does not set up keep what the file held (6,270 of 6,518 ints not -1).
- Pin tests: 78 passed, 13 skipped (`pintests.log`).

**43.9 D24, the save test, all three games: PASS [L, the same place, 12:38-12:56 EST, 1,106 s, two hosts at once; `d24-report.txt`].** x64
release-pgo `4d9ff7cd...` against the i0 release `bbc7757e...` of `3892d6efc`: parts 1-3 (writer, behaviour, cross-load) pass on tiny, standard and
huge; the only exception used is `dll-version-string`. Direct play x86 against x64 identical: tiny 36,853 rows, standard 387,196, huge (350 -> 400)
616,451. The huge game starts from a copy of HUGE_0350, so it is also the proof that an old save loads on the **32-bit** DLL and plays on as on x64. Its A/A controls (one DLL, a
continued save against the direct play) differ, as in every earlier report, and do not gate. 5652, 5603 and 5569p ran without the huge game.

**43.10 The l30 43-civ pair: IDENTICAL [L, laptop testbed, headless, job `20261218-124233-de48`, MC-B's grant #47978, 12:46-13:51 EST; `l30-compare.txt`,
`l30-runs.txt`].** The whole game `continents-large-30majors-fixed-seed.json` (30 majors, Large, VP 5.5.1 data, one host after the other): x64
release-pgo m43 `57661eda...` against the i0 release m43 `663ac034...`. Both end at turn 378 with a Science victory, 0 Lua errors; statscmp: 17
tables, 3,563,791 rows, **all the same**, the same turn, victory and row counts per table as 5652's pair on the old pins: the fix changes no play here. Wall
1,379 s and 2,484 s (no speed claim); x86 peak 278 MB working set, 320 MB private, x64 224 and 347 MB.

**43.11 Not verified.** A live game with the EXE; the `-ia` DLL of `3892d6efc` (the release take builds it); a turn-time baseline and the save times of the
new release-pgo DLL (5747 measured its own trial build). Nothing has to be run again. The release that ships this pin attaches `vp64-f3ecf56a4.profdata` (43.7).

## 44. #13914 (a city's religions sorted by a strict order) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 5813, 2026-12-19)

Evidence and scripts: `server/evidence/5813/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13914 by JohnsterID, open, one commit
`13fb31e83` on master `1301e9ec5`, +7 -2 in `CvReligionClasses.cpp`, read 2026-12-19 02:33 EST, unchanged since it was opened.
**Beneficial, to be taken (D358), on both lines in one batch.** Nothing is pushed and nothing was posted.

**44.1 The fault [C].** `CvCityReligions::RecomputeFollowers` ends with a `stable_sort` of the city's list whose comparison is "more pressure, and the
left one is not no-religion". No-religion (its pressure comes from the population) therefore equals every religion with less pressure, while those
stay ordered among themselves: no strict weak order, which `stable_sort` needs. Both pins (`f3ecf56a4`, `3892d6efc`) hold it word for word;
the i0 file equals the pull request's base file. The fix: no-religion last, the others by pressure.

**44.2 What the order decides [C, every reader of the list and of `GetReligionByAccumulatedPressure`].**
- A tie of the largest remainder in the next `RecomputeFollowers`: the first entry gets the follower. This is the one effect the pull request names.
- `CvReligionAIHelpers::ShouldRemoveHeresy`, in cities without a majority (who gets an inquisitor, and `CvHomelandAI` moving one): it reads places 0 and 1.
  With the fix place 0 is the strongest religion also where no-religion is stronger still; before, such a city answered "no" at once. **Not named by the pull request.**
- Place 1, "the second religion": a garrison's religious pressure modifier (`CvCity.cpp` 16358, 16403), the second religion's pantheon
  (`SecondReligionPantheon`; no policy of VP 5.5.1 sets it), Lua `City:GetSecondaryReligion`. Before, no-religion often stood there.
- `ComputeReligiousMajority` only when two entries tie in followers and pressure; the simulated spreads (`SimulateFollowers`) are reached from Lua only (the
  interface's preview), never by the AI.

**44.3 The two compilers [L, offline, `sortcheck.txt`].** The DLL's own text of both comparisons, built six ways (VC9 cl and clang-cl with VC9's library, 32
bit: the i0 DLL's; VS 2022 cl and clang-cl, 32 and 64 bit: the last is the x64 DLL's):

| | old | new |
|---|---|---|
| equivalence not transitive (triples of 25 entries) | 800 | 0 |
| all 112,300 lists of 2 to 6 entries: no-religion not last | 72,712 | 0 |
| the same lists: another correct stable sort (merge, bubble) gives another order | 14,704 | 0 |
| the six builds agree, lists of up to 32 entries | yes | yes |
| the six builds agree, random lists of 33, 40, 64 entries | **no: VC9 against VS 2022**; width and compiler do not matter | yes |
| the 445,283 different lists of the two games below: no-religion not last / the six builds agree | 303,748 / yes | 0 / yes |

So the old order depends on the library's algorithm, not on 32 or 64 bit. A city's list is short (7 entries at most in the games below; VP has 14 rows in
`Religions`, so at most 15), both libraries then use the same insertion sort, and **the x86 and x64 DLLs have agreed all along**: the ticket's fear does not
come true in VP. `stl-drift-sites.md` section 0 is corrected ("no such comparator was found").

**44.4 How often it acts [L, headless, VP 5.5.1 data, `census.txt`].** A scratch x64 build of the pin that also works out the new order beside the old one
(`census_5813.py`); it plays the pin's games unchanged (stats.db IDENTICAL to 5757's plays: 387,196 and 616,451 rows), so these are counts of the pin's own games:

| | Standard, turns 0 to 200 | HUGE_0350, turns 350 to 400 |
|---|---|---|
| sorts | 103,809 | 342,230 |
| no-religion not last after the old sort | 70,966 (68.4 %) | 232,848 (68.0 %) |
| place 0 differs | 1,877 (1.8 %) | 3,369 (1.0 %) |
| place 1 differs | 19,697 (19.0 %) | 9,875 (2.9 %) |
| a follower goes elsewhere (no-religion won the tie) | 5, in 5 cities, first at turn 145 | 13, in 6 cities, first at turn 354 |
| the majority changes at once | 0 | 0 |

Upstream's numbers (34,614 of 48,475 sorts, 2 of 30 ties) are of the same size.

**44.5 It changes game results [L].** The take against the pin (5757's kept D24 plays of the same pins), x64, the same games:

| Game | Result | First difference |
|---|---|---|
| Tiny, 0 to 100 | identical (36,853 rows) | none |
| Standard, 0 to 200 | different from there on (14 of 16 tables) | turn 181: two **inquisitors** of one civilization go to other cities; the follower that went elsewhere at turn 145 had changed no statistic |
| HUGE_0350, 350 to 400 | different from there on | turn 351, the first turn after the load: one **inquisitor**; three turns before the first tie |

So the larger effect is `ShouldRemoveHeresy`'s places 0 and 1 (44.2), not the tied follower [I: the one reader of the order on an inquisitor's way]. The games stay alike in kind: 15 and 16 inquisitors in the Standard game,
29 and 25 in the huge one, missionaries 124 and 129, 52 and 40 (pin, take; one game each, no claim about strength). An ordinary game with religions therefore
plays on differently from some turn after religions meet; a small or early one may not.

**44.6 So the next pin batch must hold both commits' lines together.** The 32-bit reference of the identity comparison is the i0 line of `deps/i0.lock`
(`i0-0.1b10c-pins` `3892d6efc` today; the pin batch builds its release, 43-civ and, in the release take, `-ia` DLLs). A take on one line only makes the pair part
in every game where a tie or a place acts, as #13831 did (`stl-drift-sites.md` 13.6). The batch takes:

| Line | Commits (this ticket's, on the pins of 5757) | Bundle in `C:/c5-64bit-work/5813/bundles/`, SHA-256 |
|---|---|---|
| x64 | `3718903d3` (JohnsterID's, patch id `60b976e2` = upstream's), `d081c85a6` (our `#line` numbers: `VP64_SPEED_MISSIONARY`, 4 lines) | `x64-religion-sort-strict.bundle` `111d68ab...3307` |
| i0 | `c06165a56` (the same patch id; no `#line` there) | `i0-religion-sort-strict.bundle` `faa2a6c9...b076` |

Also: a new PGO profile as always; new reference values for every comparison with an older pin's play (Standard 200, HUGE_0350 to 400, whole games: they differ on
purpose from this batch on); the two rows of `carry-row.txt` (layer upstream, class fix, as every other author's open pull request there). Neighbours: 5766
(`CvGame.cpp`) and 5812, if it gets a DLL commit. When upstream merges or changes #13914 first, take that form and compare patch ids.

**44.7 The take's own check: D24 [L, GAP #49796, 02:49-03:47 EST, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`; `d24-report.txt`].** **PASS**, tiny, standard and huge,
parts 1 to 3, the only exception `dll-version-string`: x64 fast `30185e5f...` of `d081c85a6` (0 errors, narrowing 796 sites, 0 new, 0 unresolved) against the i0
release without LTO `d0a8b21e...` of `c06165a56`. Direct play x86 against x64 identical: 36,853, 387,268 and 612,850 rows. Before the change the pair was identical
too (5757, 43.9), so the change moves both lines alike. 2,474 s at `--jobs 2` on a shared machine.

**44.8 Saves (D239) [C][L].** No field is added, moved or read otherwise: the list is saved as it stands (`Serialize`: the vector, then the majority), so only the
order of its entries differs, and the first recompute after a load sorts it. The huge game at turn 375, saved by the pin and by the
take, each loaded by both DLLs and played 3 turns: written again at once the two files are equal byte for byte but for the version string; after 3 turns the same
`final-summary.txt`; the take's save ends in equal files, the pin's in files of equal length that differ in 85 cities' lists, the same entries with no-religion
moved last (`listorder_5813.py`: 85 of 85). D24's part 3 loads across x86 and x64. So saves go both ways; a pin DLL can read the take's and the other way round.

**44.9 Not verified.** Release builds (LTO, PGO) of the take, the 43-civ pair and whole games (the pin batch's gates); a live game with the EXE, a multiplayer
game (upstream's author ran 20 LAN turns); whether the AI's inquisitors play better or worse in cities where no-religion is strongest: only that they can now act there.

## 45. Beta 10's DLL pin batch 4: K83, K87, the bridges, #13914, #13915 and the faster saves (tickets 5817, 5818, 2026-12-19)

Evidence, scripts and the table of expected results written before the runs: `server/evidence/5817/` (`plan.md`). The two branches were
pushed to VP64 2026-12-19 on the MC's order #51040; the pins, the carry rows and the profile lines come to `main` with the branch `task-5817-land2` (`handover.md` there).

**45.1 Branches [C, `clone_5817.sh`, `pick_5817.sh`, `pick-with13915.log`].** Every patch id = its source's; `linecheck55.py` OK on the ten files with
`#line`; without the `#line` numbers and the x64-only saves both lines' changes are the same.

| Commit on x64 | Commit on i0 | Source | Change |
|---|---|---|---|
| `7f9a17a52` (JohnsterID) | `e69c460c1` | 5779 (patch id `0da20c04`), cut from upstream #13894 | K83: the known-players table is read only when its length fits |
| `9e9e9bf01`, numbers `845005e1a` | `8f1823ebe` | 5812 (`69bfcb64`) | K87: an empty Remapper is filled; a missing building ID is reported |
| `4dd638aff` | `70bcf78fa` | 5766 (`23e5dfe8`) | the EXE hears of bridge building when the active team changes |
| `63445ae2b` (JohnsterID), numbers `82f890563` | `06afe4d3a` | 5813 (`60b976e2`), upstream #13914 | section 44 |
| `312df11c6` (JohnsterID), numbers `0bf2ddf37` | `461a7ac0b` | 5820 (`88d25a80`), upstream #13915 | the yields of Great Works follow religion, belief and building changes |
| `bfb1cb99b`, `696ded3ba` (OberjarlMagnus), `bb4692951`, `b79b2c97a`, `43c370d9d` | (x64 only) | 5758 | saves written in blocks, key `SaveWriteBlocks`, off |
| `b44ba16e5` | - | 5817 | the save writer's one `#line` in `CvPlayer.cpp`, nine lines lower by #13915 |

| Branch (new) | Base | Head |
|---|---|---|
| `x64-0.1b10d-pins` | x64-0.1b10c-pins `f3ecf56a4` | `b44ba16e557aa2f64dcb636265c3f810ba564260` (14 commits; Release-5.5-193-gb44ba16e55; fingerprint `9336e4e2...13a9` 511 files) |
| `i0-0.1b10d-pins` | i0-0.1b10c-pins `3892d6efc` | `461a7ac0b49720f422e939bfacbec027dca836ff` (5 commits; Release-5.5-131-g461a7ac0b4; fingerprint `e9998a76...db88` 486 files) |

The line check `line_check_0986.py` (and `layered.py --fix`) called two right numbers of the old pin in `CvCity.cpp` wrong, where a `VP64_` block has no `#line`
after it, so `--fix` would have broken them. Mended by ticket 5821 (`42f64f963`, 2026-12-19), which finds every file of both heads right and changes none (MC-B
#50358); in a checkout without that commit use `perf/evidence/0562/5322/linecheck55.py`.

**45.2 Arms.** Two changes of the batch change games on purpose (#13914, #13915). To show that nothing else does, two more x64 fast DLLs were built:
`none` (`9b625a287`, the batch without either, never carried) and `head` (`9ee95f708`, with #13914 only).

**45.3 The fixes, failing first [L, offline and headless, workstation, GAP #50316, 06:38 EST on].**
- K83: the guard test passes on both heads at 22 and 43 civilizations, and 10 checks fail on each old pin. The x86 line needs a 32-bit host
  (`guard_x86_5817.py`); in the x64 host its count is read as 8 bytes and the test fails or hangs at old pin and fix alike.
- K87: the old pin's release DLL dies in the second activation (0xC0000005, read of 0x130, RVA 0xa1c3d6); the new one plays, both activations' databases are
  equal (833 tables, 44,854 rows), and the save of each loads in the other.
- Bridges: `GameplayBridgeChanged` 0 times at the old pin and 3 times at the head after the team change.

**45.4 Nothing else changes a game [L, headless, VP 5.5.1 data, server.exe `01a5ccaf`, GAP #50316, 06:42-07:02 EST].** Against 5757's kept plays of the old pin:

| Arm | Standard, 0 to 200 | HUGE_0350, 350 to 400 |
|---|---|---|
| `none` (no #13914, no #13915) | stats.db **IDENTICAL**, 387,196 rows, final summary equal | **IDENTICAL**, 616,451 rows, final summary equal |
| `head` (#13914 only) | different from turn 181, 387,268 rows | different from turn 351, 612,850 rows |

The second row's differences are 5813's own (44.5): in all 14 tables that differ, in both games, the rows on each side, the rows only one side has and the first
differing turn are the same numbers as in `server/evidence/5813/cmp.txt`. So the fixes, the bridge message and the save code with its key off change no game, and
#13914 changes exactly what it changed alone.

**45.5 PGO profile, the first with a window that writes a save in blocks [L, GAP #50316, 07:02-07:04 EST, 125 s; `logs/train.log`].** `train.py`'s windows for 5.5.1 are now
G, L, S, W and **K**: W again with `VP64_SAVE_WRITE_BLOCKS=1`. The pgo-instr DLL `cb7e9fe9...` (LTO #50203, 667 s on the loaded machine), all five passed, 0 Lua errors.
`vp64-b44ba16e5.profdata` SHA-256 `a12e106ed779426b3342487a82dcfe1fb0bab7edb8a9fc492a400cdc9110d5dc`, 7,444,160 B, 30,228 functions, 65 of 70 `CvStreamSaveVisitor` and
2 of 2 `CvBlockSaveVisitor` functions with counts. Kept as `<pgo_dir>/vp64-b44ba16e5.profdata`. No private detail (`logs/profile-privacy.log`: the known false
findings only). Proxy model at the head: EQUAL but for names, dates and line numbers.

**45.6 D24 of the batch heads, key off: PASS [L, ticket 5820, GAP #50288, 06:30-07:12 EST, workstation, headless, VP 5.5.1 data; x64 fast `c7e25ee6...`, x86 release without LTO `50a57b31...`].**
Tiny, Standard and HUGE_0350, parts 1 to 3. Direct play x86 against x64 identical: **386,888 rows (Standard, 0 to 200) and 618,356 (HUGE_0350, 350 to 400): the new reference values of
the 5.5.1 pins**, in place of 387,196 and 616,451. Against the old pin they differ from turn 167 (#13915) and 351 (#13914). Old pin and batch each load and play the other's T375 save.

**45.7 Builds [L, workstation, below normal, one at a time].** Every build 0 errors and 0 unresolved symbols; the x64 ones 796 narrowing sites (baseline 809, **0 new**).

| Build | Result |
|---|---|
| x64 fast, arms `head` and `none` (GAP #50158) | `0a4323bf...`, `60056424...` |
| x64 pgo-instr of `b44ba16e5` (LTO #50203, 05:55-06:06 EST) | `cb7e9fe9c065a59d90f893d0f02b41bcb4c984ed8074f924858345e3694d9af0` 31,870,976 B |
| **x64 release-pgo** (LTO #50430, 07:21-07:32 EST) | `299cd35ae24b73445dae672f961767ed66ad85f67ac3dfa8e63de1ab6171e96c` 17,259,008 B (PDB `79926d73...`); unmatched 0 of 30,228, every PGO diagnostic 0 |
| **x64 release-pgo, 43 civilizations** (the same place) | `65c9bab45f2da72f17faa2e28ad5043730b5e0c217751b4cd4138c941a19aba6` 17,312,256 B (PDB `f3275bef...`); unmatched 30 of 30,228 (0.1 %, threshold 1 %) |
| **i0 release** of `461a7ac0b` (the same place) | `55c8ba90e558089462a66ebc868883fe4278cc4d775942300e7130e175afecaf` 12,170,752 B; laid out as `<pins_dir>/dlls/i0ship-461a7ac0` |
| **i0 release, 43 civilizations** (the same place) | `c938678cc60cdf37934a7221d7d7fe20a6d17863d1273a9bc74a60ccb4663b9c` 12,137,984 B; `<pins_dir>/dlls/i0ship-461a7ac0-m43` |
| i0 release with the `-ia` patch (the same place; for the live look, not kept) | `b96ba2fc6ea08683ae78d4c422189900981a9910ba81bc86d222bb63f2772af5` 12,490,752 B |

Version strings: `Release-5.5-193-gb44ba16e55 Copy`, `...+m43 Copy`. Kept whole: `F:/c5-64bit-work/keep/pin-b44ba16e5-release-pgo` and `pin-b44ba16e5-m43-release-pgo`.

**The key-off side does not pay for window K** `[C, savecode_5817.py on the two DLLs' maps, logs/savecode.txt]`: against 5758's release-pgo DLL of the same save code (profile without K), 182 of the
193 save functions are the same instruction for instruction, 11 differ by a few, 50,094 against 50,114 instructions in all.

**45.8 The release DLLs [L, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`, GAP #50536, 08:03-08:45 EST].**
- `299cd35a...`, the x64 DLL that ships, plays Standard 0 to 200 and HUGE_0350 350 to 400 **IDENTICAL** to 45.6's x64 fast DLL: 386,888 and 618,356 rows, final summaries equal.
- D24 with the save key **on** (`VP64_SAVE_WRITE_BLOCKS=1`), `299cd35a...` against the x86 release `55c8ba90...`: **PASS**, Tiny and Standard, parts 1 to 3; the only exception used is
  `dll-version-string`; the key's sections were open in 20 of 20 counter files (`d24key-report.txt`).
- 43 civilizations, `65c9bab4...` against `c938678c...`, `run_d10.py --games large30` (30 majors, 100 turns, saves at turn 25): **PASS**, parts 1 to 3 (`pair43-report.txt`).
- Pin tests: 78 passed, 13 skipped, as at the last pin.

**45.9 Save corpus (D239) [L, GAP #50719, 08:46-08:53 EST; `logs/corpus-compare.txt`].** No field is added, moved or read otherwise. Eight project saves of Tiny to Huge games and one that the
released 0.1b9h1 wrote in a live game, loaded, written at once, played one turn and written again by the old pin `4d9ff7cd...` and by `299cd35a...` with the key off and on:
key off = key on in every file byte for byte and in every write to the stream, and what old and new pin write at once is the same but for the version text, for all nine.

**A game that is saved, loaded and saved again does not give the same bytes, with the old pin alone** [L, 2026-12-19]: the old pin, loading what is its own save of HUGE_0350 but for the version text,
ends one turn later 40 bytes longer and with 11.5 million bytes at other places than when it loads the original save. Compare a DLL on another's save with the same DLL on the save it wrote
**itself**, through one file path, never with the game loaded from the original (`corpus_5817.py cross`; the first form of the check did that and was red for this reason only).
With that control [L, GAP of #50731, 08:56-09:04 EST, 36 loads, `logs/corpusx.log`]: for **all nine saves** the new DLL plays on from the old pin's save as from its own, and the old pin from the
new DLL's as from its own: the body written at once, the body one turn later (both without the version text) and the final summary are equal. So saves go both ways between 0.1b9h1's pin and this one.

**45.10 Live, the x64 DLL that ships [L, c5h-551-a, EXE 26577625, SLOT START #50884, 09:39-10:13 EST, `299cd35a...` over the published 0.1b9h1, save key on; `logs/live-look.txt`].**
- Three activations of the mods in ONE process, with a stand-in mod that leaves a TEMP table with AUTOINCREMENT (K87): a new Tiny game, 2 turns, saved; Exit to Main Menu, MODS, NEXT, BACK, that
  save loaded from the menu, 2 turns; the menu once more, PLAY NOW, 1 turn. No box, no report. The refill ran 0, 1 and 1 times in boots 1, 2 and 3. 0.1b9h1's DLL dies in boot 2 (K87, 5812).
- The key's sections were open in 3 of 3 counter files; the autosave written live loads headless in the same DLL and plays 2 turns.
- Bridges: observer and back to America (tech Engineering): 27 decks handed over, 27 usable, they reach the placer. Ticket 5766 had 27 with its change and no deck at the placer before it.

**45.11 The x86 line's second activation.** `act86_5817.py`, both RELEASE DLLs in the 32-bit headless host on the two databases of 45.3's test [L, GAP #50995, 10:20 EST, `logs/act86.log`]: the old x86 pin
`bbc7757e...` plays on the first and dies on the second activation's (0xC0000005, read of 0x104, file offset 0x3dd213); the new one `55c8ba90...` plays on both, final states equal.
Live, the instance-aware test build `b96ba2fc...` played and saved a game and ended 0xC0000005 at the second MODS, NEXT, BACK (10:12:22 EST), when the EXE unloads the DLL [L]; that is K24: the same steps with `VP_MEMIMPORTS=0` added, on the other test copy,
pass [L, c5h-551-b, SLOT START #51028, 10:28-10:40 EST]: three activations in one process, the save loaded from the menu in the second, no box; xml.log names the refill ("filled with 92 tables")
once in each of boots 2 and 3 and not in boot 1. **With MemoryImports on, the test build can never show a second activation, at any pin.**

**45.12 Not verified.** 5779's crash with a base-game host of a network game, live (K83: the guard is shown by its test only); any multiplayer game; a whole 43-civ game live; other machines than the workstation; the
speed of the faster saves with this profile and key on (5758 measured it on its own build); what players feel of #13914 and #13915.

## 46. #13915 (the yields of Great Works kept up to date) for both VP 5.5.1 pin lines, in beta 10's pin batch (ticket 5820, 2026-12-19)

Evidence and scripts: `server/evidence/5820/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13915 by JohnsterID, open, one commit `0e524601c`, +25 -1 in
`CvBuildingClasses.cpp`, `CvCity.cpp`, `CvPlayer.cpp`, `CvReligionClasses.cpp`, read 2026-12-19. **VERDICT: take it, on both lines in one batch (D358).** It is in beta 10's batch (5817: x64
`b44ba16e5`, i0 `461a7ac0b`; on the old pins x64 `08b05352e` + our `#line` numbers `d29f81872`, i0 `430730a7d`; patch id `88d25a80` = upstream's everywhere).
Nothing was sent upstream and nothing is pushed.

**What a player notices.** Culture and Tourism from Great Works change at once when a city's religion, a belief, a policy or a Tourism building changes; before,
the old number stayed until that city's next turn, and the Tourism of that turn counted too little (or too much). A game loaded from a save goes on exactly as the
game that was not left, as far as Great Works decide it.

**46.1 The store [C, read in both pins `f3ecf56a4`, `3892d6efc` and in the pull request].** `CvCity::m_GwYieldCache` keeps, per yield, what the city's Great
Works give (`GetBaseYieldRateFromGreatWorksTimes100`: -1 = not worked out, then `CvCityBuildings::GetYieldFromGreatWorksTimes100`). It is not in the save. Every
work-out of a city's yields reads it (`getBaseYieldRateTimes100`). The pins clear it at the city's `doTurn`, in `SetBuildingGreatWork`, on a local Great Work or
local theme bonus and on a player-wide Great Work bonus (policy, World Congress). What its number also depends on, and who clears it now:

| Input | Cleared in the pins | With #13915 |
|---|---|---|
| majority religion, its beliefs (enhanced, reformed), population | no | `UpdateReligion` |
| a Tourism percent for Great Works, of the city (Hotel and the like) or of the player | no | both change functions, `UpdateReligion` |
| a building with Great Works lost or added | no | `processBuilding`, at its start and, through `UpdateReligion`, at its end |
| state religion (Reformation beliefs) | no | `SetStateReligion`, every city of the player |
| policies: the theming bonus, bonuses of art, artifacts, music, writing, film, relics | no | `processPolicies` ends with `UpdateReligion` of every city; **the pull request does not name it** |
| the owner of a religion's holy city (Reformation beliefs only) | no | only when the state religion changes as well: **the one hole left in Vox Populi** |
| the capital, for the trait's theming bonus | no | no; `CapitalThemingBonusModifier` is 0 in VP's `France.sql`, so only the Community Patch alone has it |

**The hole, as a player would meet it:** you founded religion A; you conquer the holy city of religion B, whose founder took the Reformation belief Unity of
the Prophets (+3 Culture per Great Work in the cities of the holy city's owner that follow B); a city of yours follows B and holds Great Works. Its +3 Culture
come at that city's next turn, not at once; the other way round when you lose that holy city. The pins do the same; nothing new comes in.

**46.2 What a reload does to it [C].** The pull request says that a loaded game counts the right values. Not quite: the influence (`CvPlayerCulture::DoTurn` ->
`GetTourism` -> `getYieldRateTimes100`, whose `bUseCachedValue` is true unless told otherwise) and most of the AI read the city's finished yields
`m_aiStaticCityYield`, and these are in the save. Straight after a load both games hold the same numbers. They part at the next refresh of that city
(`UpdateCityYields`: a citizen moved, a trade route, a follower more): the running game works with the old store, the loaded one with an empty one.

**46.3 Machines, x86 and x64, threads [C].** Integer sums only: no rounding between types, no random number, and no order of a list that matters (the list of
existing buildings may stand in another order after a load, `d10-save-identity-test.md` section 2; a sum does not see it). The clear writes -1 and works nothing
out, so clearing in the middle of a change is safe; what is read in the middle is cleared again by the `UpdateReligion` at the end. The store is also filled by the
interface's reads (Lua `City:GetBaseYieldRateFromGreatWorks`, yield tooltips), that is, at another moment on each player's machine: harmless when every change clears it,
one more way for two machines to part as long as some do not. No field is added, moved or read otherwise, so saves keep their form.

**46.4 How often it happens, and what is left of it with the change [L, headless, x64, VP 5.5.1 data, `counts.txt`].** `probe_5820.py` in a scratch build works every
filled entry out anew and compares. The pin's probe build plays as the pin (387,196 and 616,451 rows identical to 5757's plays), so these are the pin's own games:

| | Standard, 0 to 200, pin | with #13915 | HUGE_0350, 350 to 400, pin | with #13915 |
|---|---|---|---|---|
| out of date when the influence is counted, city turns (turns) | 17 (11) | 0 | 8 (8) | 0 |
| of these the Tourism | 6 (4) | 0 | 6 (6) | 0 |
| out of date at the end of `CvGame::doTurn`, where a network game saves | 17 (11) | 0 | 8 (8) | 0 |
| first turn | 138 | none | 353 | none |
| read while out of date, city turns | 25 | 4, all within one call | 15 | 0 |
| the store's recalculations per turn, time | 839, 0.5 ms | 1,352, 1.2 ms | 3,023, 7.8 ms | 4,647, 10.5 ms |

Examples (what the city's works give, stored and right): Tourism 14 for 19 and 28 for 37 (a theming policy, turn 183: not named by the pull request), 44.5 for 53.5 and
118.5 for 153.5 (Tourism buildings); Culture 5 for 8 and 43 for 58 (a Reformation belief, turn 166), 31 for 25 (a lost follower majority). So up to 26 % of a city's
Great Works Tourism and 37 % of their Culture were missing for a turn. The 4 reads left with the change happen inside `AddReformationBelief`: `UpdateAllCitiesThisReligion`
updates city after city, and the first one's update already reads the others; each is cleared a moment later and no byte of the save depends on it (46.6).
The cost, 2.7 ms a turn in the huge late game, is 0.03 % of its turn (9.4 s here, three games at once) and needs no work.

**46.5 It changes the AI's games [L].** #13915 alone against the pin, x64:

| Game | Result | First difference |
|---|---|---|
| Standard, 0 to 200 | different from there on (14 of 16 tables) | turn 167: Babylon took its Reformation belief in turn 166, has its Culture one turn earlier and buys something else |
| HUGE_0350, 350 to 400 | different at the very end (9 of 15 tables) | turn 399, though the Tourism of turn 353 was already another |

These games are the batch's, too: 5817's heads hold #13914 and #13915 together. Their plays (46.7) leave the pin's at turn 167 (Standard, #13915 first) and at turn 351
(huge, #13914 first), and 5817's arm with #13914 alone at turns 167 and 361. No claim about the AI's strength: one game each.

**46.6 Save, reload, go on [L, headless, the same two games; the store alone first, then a real save and load; `cmp.txt`].**

| Compared | pin | with #13915 |
|---|---|---|
| the store forgotten after every turn (what a reload does to it) against the plain play: every byte of the last save | Standard equal; **huge different**: one number, 300,600 for 300,800 (twice the same; which field is not found), no statistic | **equal in both games** |
| the store forgotten once at turn 186 (Standard) and 357 (huge), each a turn with an old Tourism number in it, 3 turns on | equal | equal |
| saved at that turn, loaded in a new process, 3 turns on, against the running game | different from the first turn on | **different from the first turn on** (huge: the very same rows of the statistics as in the pin) |

So the change does what it says: with it nothing of this store outlives a reload. But (a) in the pin the effect is small: the old number is read a few times before the
city's next turn clears it, and in 250 turns it moved one number of a save; and (b) **a loaded game does not play on as the running one, with or without the change**, because of
other state (known: `d10-save-identity-test.md` section 2). The ticket's "a game saved and reloaded plays on identical" is therefore shown for this store, not for the game.

**One such other state, found here [C], with a far larger effect on the same number [L].** `CvPlayerCulture::m_iBoredomCache` (and `m_iBoredomCacheTurn`) is not in
`CvPlayerCulture::Serialize`. `CvPlayerCulture::DoTurn` sets it at its end, and the next turn's `GetTourismModifierWith` adds the difference of two players' values to the influence modifier (VP only).
After a load it is 0 for everybody until the next `DoTurn`. In the huge game loaded at turn 357 the influence gained in that turn differs for **all seven** living major civilizations (a player's gain
on all others together, loaded against running: -20 % to +19 %), and from the next turn on the gains are equal again but for one player. The
Standard game loaded at turn 186 shows the same (all seven, -5 % to +3 %, then equal but for two players). Measured on the pin's probe; the change does not touch it. That this store is the whole of
it was not shown here. **Shown and mended by 5828 the same day (`save-determinism.md` 2d):** it is the whole of it but for a part of one player's gain on huge; a lost value raises the gain of the
players counted later in the turn, so both signs follow from it (an earlier sentence here held that it can only lower a gain). Not part of #13915.

**46.7 D24 and saves [L, GAP #50288, 06:30-07:13 EST, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`; `d24-report.txt`].** On 5817's batch heads, so with #13914, K83, K87 and the
faster saves (its key off): **PASS**, tiny, standard and huge, parts 1 to 3, the only exception `dll-version-string`: x64 fast `c7e25ee6...` of `b44ba16e5` (0 errors, narrowing 796 sites, 0 new,
0 unresolved) against the i0 release without LTO `50a57b31...` of `461a7ac0b`. Direct play x86 against x64 identical: 36,853, 386,888 and 618,356 rows. Saves (D239): the huge game at turn 375 saved by
the pin and by the batch, each loaded by both DLLs and played 3 turns: written again at once equal byte for byte but for the version string, the same statistics and `final-summary.txt` after 3 turns;
the batch's save ends in equal files, the pin's in files that differ in 85 cities' religion lists, the same entries in #13914's order (`listorder_5813.py`: 85 of 85). Nothing of #13915 is in a save.

**46.8 Multiplayer rejoins (epic 5393).** A player who joins a running game, or a forced resync, starts from the host's save with an empty store, while a machine that kept running holds the old number: the save
point is `CvGame::doTurn`'s end, where the pin has old entries in 11 of 200 and 8 of 50 turns. Until the city's next turn the two machines can work out other yields, and then they are out of sync [I: not played
in a network game here; upstream's author reports a LAN game with forced resyncs]. The change removes this one cause. The boredom value of 46.6 is the same kind of fault on the same road, and acts after every load in
Vox Populi; a rejoin is not proven clean until that is settled
(settled by 5828, a commit that waits for a pin batch: `save-determinism.md` 2d, `mp-fault-causes.md` MP11; no network game was played).

**46.9 Not verified.** Release builds (LTO, PGO) and the 43-civ pair (the batch's gates); a live game with the EXE, a multiplayer game; 46.1's hole was read, not played; which field of the save
the two bytes of 46.6 are. If upstream merges or changes #13915 first, take that form and compare patch ids.

## 47. Fork pull request #95 (the danger cache cleared when a conditional promotion switches), x64 line only, for beta 10's pin batch (ticket 5620, 2026-12-19)

Evidence and scripts: `server/evidence/5620/` (README there). VoxPopuliTeam/VP64 #95 by CIVITAS-John (trusted list, D358), opened 2026-12-15, one commit `563c35f99` on the fork's
master: 4 lines in `CvUnit.cpp` and one line of the fork's copy of `speedup-danger.md`. Found by reading; the request has no save. **VERDICT: take it on the x64 line, in beta 10's
pin batch (D358). The fault is real and is our own cache's; Vox Populi's own data does not meet it, a mod can.** The commit on the batch head `b44ba16e5` is `ddb740793` (the
contributor as author with their GitHub address, patch id `34e88721` = the request's), as text `server/evidence/5620/patches/pr95-x64-on-b44ba16e5.patch`. Nothing is pushed by this
ticket now; the branch `take/vp64-pr95-x64-551` (`2fc2fabdd`, 2026-12-15, on the old pin `1ce8dcba5`) is on the fork and is **not to be used**: wrong base, and its author line is not the
GitHub address.

**What a player notices.** In Vox Populi alone: nothing, the games are the same to the last byte. With a mod whose promotion works only under a condition (full health, a general
nearby) and changes how a unit moves: the AI could judge for the rest of that turn where an enemy can strike by the movement the enemy had before. It is an AI judgement, never a wrong
rule, a crash or a damaged save.

**47.1 The fault [C, b44ba16e5].** The cache (`research/08-performance/speedup-danger.md`) keeps each unit's reach for one game turn. `CvPlayer::setTurnActive(true)` calls
`CvUnit::updateConditionalPromotions` for every unit of the player whose turn starts; that switches promotions with `setPromotionActive`, not through `setHasPromotion`, where the clearing
(`VP64Danger::PlotScope`) stands. Its test on use compares moves, maximum moves, damage, type and the like, not the cost of a tile. So when the maximum moves stay the same, the reach
searched in an earlier player's turn stays, and a later player's danger map gets it. `setPromotionActive` is the only writer of every movement counter a promotion has (rough ground, terrain
cost, rivers, amphibious, hover, flat cost, half and double moves, impassable, embarking), and these two are its only callers: the request closes the whole class for promotions.
The 32-bit line cannot have the fault (no danger cache at `461a7ac0b`): nothing to take there. Save format: nothing of the cache is saved.

**47.2 Vox Populi's four conditional promotions [C, the 5.5.1 test database, `case_5620.py --list`].** Longbowman (range +1, full health), Armada (combat +6, full health), Legion (work rate,
near a general), Ballista (moves +1, near a general). None changes what a tile costs, and the Ballista's move is in the cache's own test.

**47.3 The counts [L, headless x64, VP 5.5.1, `probe_5620.py` in two scratch builds, `cmp-first-place.txt`; the expected results stood in `plan.md` before the first run].** The pin's counter
build plays the batch's games (386,888 and 618,356 rows identical to 5817's). "Wrong" = the kept answer differs from a search made at that moment.

| Game | Switches | Pin: old entry stays | Pin: handed out, of these wrong | With the change: stays, handed out | Every answer searched again (change) |
|---|---|---|---|---|---|
| Standard 0 to 200, the batch's | 0 | 0 | 0 | 0, 0 | 18,963, wrong 0 |
| HUGE_0350 350 to 400, the batch's | 0 | 0 | 0 | 0, 0 | 46,051, wrong 0 |
| Standard 0 to 200 with England, Rome, Spain, the Huns | 132 (95 with other maximum moves) | 1 | 0 | 0, 0 | 26,506, wrong 0 |
| scripted case: Standard 0 to 200, six common promotions active at full health only and then free of terrain costs | 2,417 | 77 (39 turns) | 37, **36 wrong** (11 turns) | 0, 0 | 17,300, wrong 0 |

The wrong reaches were too large 14 times and too small 19 times (46 tiles for 34, 7 for 19), three times the same tiles with other moves left. All 36 came from a switch, none from another place.
Most switches do no harm because no one has asked for the unit's reach yet in that game turn (1,588 of 2,417).

**47.4 Does a decision change? [L]** Pin, change and the game without the cache (`C5_5620_NOCACHE=1`, every reach searched as in the 32-bit DLL) are IDENTICAL in the statistics and in every byte of the
last save: in Vox Populi's games, and in the scripted case too. Two more maps with the scripted case (seeds 11/12 and 21/22; 181 and 250 old entries, 24 and 38
handed out): the pin is IDENTICAL to the game without the cache there too (308,102 and 371,139 rows, every byte of the save). So 99 old answers in three 200-turn games moved no decision of the AI. That an old answer
can move one is [I]: it goes into the danger of a tile, which the AI reads all the time. `cmp-second-place.txt`.

**47.5 What it costs [L].** Clearings and searches more than the pin, per game: huge 0 of 29,353 searches (no such unit in that game: 0 % of its turn); with England, Rome and Spain 26 of 48,126 in 200 turns,
about 1 ms in the whole game; the scripted case 340 of 39,059, 1.7 searches or 0.07 ms per turn. All reach searches of the huge game together take 65 ms per turn, 1.3 % of its 5 s: the
change cannot come near 0.1 %. (Times of one run with three games at once: sizes, not a timing claim.)

**47.6 D24, the batch head with the change, x64 against x86 [L].** **PASS** for tiny and standard in all three parts, 36,853 and 386,888 rows, the only exception `dll-version-string` (`d24-report.txt`; x64 fast `2b0bc7a8`, x86 without LTO `50a57b31` of
`461a7ac0b`); its Standard play equals the batch's. Not run: huge, and no release-pgo DLL was built (the pin batch builds its own).
**With `VP64_SPEED_DANGER` off [C, `define_off.log`]** the file's text is the pin's (34,781 lines equal); only line numbers after 22036 move by 4. The pull request's thread was promised a release
DLL built with the speedup on and off: the off side is shown by this equality, not by a build.

**47.7 Other places where a reach can change without a clearing [C, all inputs of the search gone through at b44ba16e5].**

| Place | What changes | Who can meet it | State |
|---|---|---|---|
| `CvCity::setDamage` (CvCity.cpp) | an enemy city at full damage can be entered (`CvUnit::canMoveInto`); for a unit out of attacks with a garrison inside, the kept reach has or lacks the city's tile | Vox Populi, rare | our own line, `73fa0ca2b` on top of the change (`patches/city-damage-on-ddb740793.patch`): clears the tile when the city reaches or leaves full damage. **No run met the fault**: 70 such moments in four games (13 with a garrison), no wrong answer. Standard and Huge with it are IDENTICAL to the change alone. Proposed for the same batch: the same class of fault, no cost, nothing changes where it is not met |
| `CvPlayer::incrementGreatGeneralsCreated` (CvPlayer.cpp) | the first great general lets units cross mountains (trait column `CrossesMountainsAfterGreatGeneral`) | mods only: no trait of VP 5.5.1 has it | open, one line (`VP64Danger::PlayerEvent`) if someone wants it |
| Lua `Unit:SetBaseCombatStrength` from or to 0 | a civilian becomes a combat unit or back | mods only | open |

## 48. #13917 (a player's unit supply is stored only by the game's own update) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 5826, 2026-12-19)

Evidence and scripts: `server/evidence/5826/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13917 by JohnsterID (trusted, D358), open, not merged, one commit `627b02875`, +7 -2 in
`CvPlayer.cpp`, read 2026-12-19. **VERDICT: take it now, on both lines, in the next pin batch; do not wait for upstream's merge.** It mends a fault that Vox Populi's own game has in VP64 too, and a
game in which no screen asks plays exactly as before. The commits on beta 10's batch heads: x64 `e388c2f68` + our `#line` number `970a08704` (on `b44ba16e5`), i0 `461b72ae7` (on `461a7ac0b`);
patch id `660d332d` = upstream's on both. Nothing was sent upstream and nothing is pushed.

**What a player notices.** In single player: the AI and the cities no longer depend on when the top panel or a city banner was drawn. In a network game: one way for two machines to part
is gone, a real desync cause (`mp-fault-causes.md` MP13: a city's Production and Growth, a unit an AI buys). It was rare, see 48.3. Nothing on the screen looks different.

**48.1 The store [C, read in `b44ba16e5`, `461a7ac0b` and in the pull request].** `CvPlayer::m_iNumUnitsSuppliedCached` and `...CachedWarWeariness` (the unit supply before and after war
weariness; -1 = empty; not in the save) are filled by the first `GetNumUnitsSupplied` after they were emptied, whoever asks.

| | Where |
|---|---|
| emptied | the start of `CvPlayer::doTurn`; `CalculateNetHappiness`, which runs many times inside a turn (population, garrison, building, policy, technology, a plot that changes hands, a deal, war, a trade route); a city founded or lost; a Great Person spent that gives supply |
| **not** emptied, though the number changes | war weariness after fights, the empire's military value it is divided by, the era, `SetWarWeariness` |
| filled in the pin | by the game, or by a question of the interface |

The number of a turn is therefore the number of the moment of the first read. The game's own moment is the same on every machine; the moment a screen is drawn is not.

**What the number decides [C, every reader].** Each unit over the limit costs 5 % of Production and 5 % of Growth in **all** cities of the player (Vox Populi; 10 % of Production in the Community Patch
alone; at most 70 %). "Is there room for a unit" decides what an AI city may train (`CvCity::canTrain`), the AI's choice of units and buildings, upgrades, disbanding, the price the AI sees in a strategic resource,
whether a city-state gives a unit, free units of some improvements and traits, purchases with Faith.

**48.2 Which questions of the interface reach it in VP64 [C; counts L, `server/evidence/2800/live/H-off/proxy-lua-calls.tsv`].** The interface's Lua runs in the EXE; every call crosses to the server on the
`ui` channel and is answered there outside `Update` (`proxy-design.md`).

| Asked by | Functions | Calls in that run |
|---|---|---|
| city banners, city list, city screen | `City:GetProductionTurnsLeft` and its sisters, production and Growth tooltips, `CanTrain` | `GetProductionTurnsLeft` 3,044 |
| top panel, military overview | `Player:GetNumUnitsSupplied`, `GetNumUnitsOutOfSupply`, `GetUnitProductionMaintenanceMod` | `GetNumUnitsSupplied` 329 |
| the EXE itself | city yields, turns to grow: the city's finished yields, no supply | - |

- **The change covers all of them [C].** It sits in the one function that fills the store and asks `CvGame::IsGameCoreUpdate()` (section 25), in the server true only inside the dispatch of `Update`. One road would pass it: Lua
  code of the interface that the game calls **during** `Update` (a `GameEvents` hook) and that asks for supply or production. No file of Vox Populi, the Community Patch or EUI does both [C, a search of all Lua files]; a
  mod could.
- A human's orders (`Response...` handlers) also run outside `Update` in the server: they read without storing. Every machine handles an order at the same place of the game, so nothing parts.
- **The proxy keeps no answer of this kind [C]:** none of these functions is in `proxy/model/lua-pure-bindings.tsv` or `pure-methods.tsv`, and `derive_purity.py` on the take keeps the same 170 rows as on the pin.
- No field is added, moved or read otherwise: the save's form stays. A question to an empty store now works the number out each time until the game has read it.

**48.3 What the fault does [L, headless x64, VP 5.5.1; a scratch server puts questions between the game's updates; `cmp.txt`, `counts.txt`].** A question alone is not enough: the number must change between the question and the
game's first read, with nothing emptying the store. Two copies of one game, one asked and one not; compared are the statistics and every byte of the last save.

| Case | Pin | With #13917 |
|---|---|---|
| **Failing first.** Standard, turn 200, 3 turns: in both copies war weariness is raised for six players right after the store was emptied; one copy asks for the supply just before | **different from turn 201**: the question stored 46 for 30 (Spain), 49 for 32 (Brazil). Spain gets 60 Faith that the other copy does not, gold differs for three players, a worker stands elsewhere | **equal, every byte** |
| Standard 0 to 200, the supply of every living player asked after every update (117,746 questions) | equal. The game read a number that a question had stored and that was no longer right 5 times (4 turns; once it changed "is there room") | equal to the pin not asked |
| HUGE_0350 350 to 400, the same (40,546 questions) | equal; 1 such read | equal to the pin not asked |
| both games, what the top panel and the banners ask | not run | equal to the pin not asked |
| Standard, a question at the worst moment: always right after the store was emptied | **different from turn 126** (15 of 16 tables): 62 such reads in 47 turns. In turn 125 Carthage has 35 units and room for 35, the question had stored 36: the AI sees room, and a Knight comes where an Atlas Elephant stood | **equal** (the counter build with the change's rule: 28,798 questions, none stored) |
| HUGE_0350, the same | equal, though 50 such reads in 19 turns | not run |

So the fault is real and moves games, and it is rare: in 250 turns of asking after every update no decision moved. The first and the fifth case are made by hand (the moment is chosen, the questions and the code that
answers are the game's own). Upstream's author reports it from a LAN game (the host stored 20 for 19). It was not looked for in a network game here.

**48.4 It does not change the AI's games [L].** Not asked, pin against take: equal in all three games above, statistics and every byte of the save (but the GUIDs of a new game). Unlike #13914 and #13915 this take needs no new reference values.

**48.5 D24 and saves [L].** Workstation, headless, 12:59-13:58 EST, GAP #51503, scratch `server.exe` `5675aeda`; `d24-report.txt`. **D24 PASS**, tiny, standard and huge, parts 1 to 3, the only exception `dll-version-string`:
x64 fast `6f2998ee...` of `970a08704` (0 errors, narrowing 796 sites, 0 new, 0 unresolved) against the i0 release without LTO `13fd0f60...` of `461b72ae7`; direct play x86 against x64 identical: 36,853, 386,888 and 618,356 rows.
Its Standard and huge plays are the pin's (48.4). Saves (D239): the huge games' last saves (turn 400) of pin and take, each loaded by both DLLs: written again at once equal byte for byte, after 3 turns
equal byte for byte, statistics and summary too.

**48.6 What is left of it.**
- **The game's own old numbers stay, the same on every machine [L].** The game itself goes on with a number that is no longer right 365 times in 200 Standard turns and 141 times in 50 huge turns; why is in 48.1, most likely war weariness [I]. That is
  Vox Populi's behaviour on every machine alike; #13917 does not touch it.
- **A player who joins a running game [I].** The joiner starts with an empty store, the host may hold such an old number: the same kind of fault as 46.8, smaller, since each player's next `doTurn` empties it. Not measured.

**48.7 Sibling stores in `CvPlayer` and around it: an interface question fills them in the same way [C; listed, not mended].**

| Store | Asked by | Read by the game | State |
|---|---|---|---|
| `updateMightStatistics`: military, economic, nuclear and production might, once per game turn, **in the save and in the sync checksum** | `GetMilitaryMight` in Demographics.lua and WhosWinningPopup.lua | victory and war judgement of the AI, city-state gifts and bullying, seeds of `CvSeeder` | the nearest twin. Every major's might asked after every update: Standard 0 to 200 and HUGE_0350 equal to the game not asked [L], so no moment in which it mattered was met. Proposed as a ticket. **2026-12-20 (5847, 48.9): the store is never empty at a point between Updates in AI games (barbarians aside): no change** |
| `updatePlotFoundValues`, per turn | `GetRecommendedFoundCityPlots`, when a settler is selected | the settler AI, the player's own values | **2026-12-20 (5847, 48.9): a fault (asked between Updates the game parts); fixed on both lines, local, for the next pin batch** |
| `CvDealAI` research rates per turn, item values per slice | the trade screen | deals of the AI | to be read |
| `CvPlayerCulture::m_influenceTrendCache`, per slice | CultureOverview.lua | diplomacy AI | lives one slice; see `save-determinism.md` 2g (5843: only the update fills it, Init empties it) |
| missionary targets, citadel targets | nothing found | religion and tactical AI | no fault seen |
| Great Works yields (46), a unit's stored path (`save-determinism.md` 2c), boredom (`save-determinism.md` 2d) | | | handled there |

**48.8 Not verified.** A release build (LTO, PGO) and the 43-civ pair (the batch's gates); the live game with the EXE; a network game; what the screen asks on the pin (only with the take). If upstream merges or changes #13917 first, take that form
and compare patch ids.

**48.9 The two nearest siblings of 48.7 asked at a bad moment (ticket 5847, 2026-12-19; evidence and scripts `server/evidence/5847/`, README there).**

*The stores [C, read at the pin x64-0.1b10e-pins `e90b3913f`].*
- **Might.** `CvPlayer::updateMightStatistics` stores military (with nuclear), nuclear, economic and production might and the turn of the store,
  `m_iTurnSliceMightRecomputed`. Every getter (`GetMilitaryMight`, `getPower`, `GetEconomicMight`, `GetProductionMight`, `GetNuclearMight`, the land,
  sea and air might) stores when that turn is older than the game turn: the first read of a game turn stores, whoever reads. The store is emptied
  only by the turn change (`CvGame::doTurn`, `incrementGameTurn`; `ResetMightCalcTurn` has no caller); a nuke built or lost stores at once. The
  four values and the turn are in the save **and are sync variables** (`SYNC_ARCHIVE_VAR` in `CvPlayer.h`; a sync variable that differs between
  two machines is logged by `CvSyncVarLogDesync` and marks the game desynced, `CvSerialize.h`); land, sea and air might are neither. Asked by the
  interface: `Demographics.lua` (CP and VP) and `WhosWinningPopup.lua` (VP) for every major, `Player:GetMilitaryMightForCS` (the city-state
  screen's bully figures) for every major; read by the game: diplomacy and grand-strategy AI, deal values, city-state bullying and gifts,
  League votes, espionage, the replay data, seeds of `CvSeeder`.
- **Plot found values.** `CvPlayer::updatePlotFoundValues` fills `m_viPlotFoundValues` for the whole map and stores the turn
  (`m_iPlotFoundValuesUpdateTurn`); emptied by the turn change and by `CvPlayerManager::Refresh` (every war declared or peace made,
  `CvTeam.cpp`; a load). **Not in the save, not a sync variable**: a value that differs reaches another machine only through what the game decides
  with it. Asked by the interface: `Player:GetRecommendedFoundCityPlots` (`InGame.lua`, a settler selected, only when the player has a city) and
  `CvUnit::isActionRecommended` -> `CvPlot::isBestAdjacentFoundValue` (the found-city button's recommendation, a settler selected, also before
  the first city), both for the active (local) player's own values; Lua `AI_foundValue`/`AI_updateFoundValues` (no file of CP, VP or EUI calls
  them). Read by the game: the settler AI (homeland, operations), `HaveGoodSettlePlot` in the economic and city strategy AI, which runs for
  humans too (`doTurnPostDiplomacy`), and `foundCity`'s first city of a major (`CvGame::NewCapitalFounded`, the city quality reference all AIs
  use).
- **A second channel of the found values [C].** `updatePlotFoundValues` first calls `ComputeFlavorMultipliers(this)` on the one shared
  `CvSiteEvaluatorForSettler`; `PlotFertilityValue` reads those multipliers without setting them (the AI's exploration scoring,
  `CvPlot.cpp` 11598). So a question that fills a player's store also leaves that player's multipliers for the next exploration score of
  any AI, even when the stored values themselves would come out equal.

*The probe [L, laptop, headless x64 server 55b750d0 with the probe DLL `fadc2573` (fast, `probe_5847.py` on `e90b3913f`), VP 5.5.1 data of
5381's item (t); job `20261219-233444-8f13`, 2026-12-19 23:39-23:44 EST, TB_GRANT #52100; `results/job1-standard/`].* One Standard new game
(`continents-standard-fixed-seed.json`) to turn 120, six copies. At the start of every `CvGame::update` (the state a question between two
Updates sees: 3,001 such points, 25 a turn) the probe works out, without storing, what a question would store; `C5_5847_ASK` makes the
questions. Every copy against the copy `out` (probe counting, nothing asked): statistics (`statscmp.py`) and the last save's body
(`bodycmp_5820.py`).

| Copy | What is asked, when | Statistics | Save |
|---|---|---|---|
| plain | nothing, the probe off | IDENTICAL (96,896 rows) | EQUAL (the counting changes nothing) |
| ask1 | every major's might, between Updates | IDENTICAL | EQUAL |
| **ask2** | every major's plot found values, between Updates | **DIFFERENT from turn 52** (`BuildingInstantYields` first) | **DIFFERENT** |
| race4 | every major's might right after the turn change, inside the Update (no question reaches this moment) | IDENTICAL | 10 bytes differ (stored might values) |
| race8 | the found values right after the turn change and after each `Refresh`, inside the Update | DIFFERENT from turn 52 | DIFFERENT |

- **Might: no moment met [L].** Of 3,000 stores by the game, 2,880 (every major and every city-state, every turn) happened in the Update of the
  turn change, before any point between Updates; the other 120 are the barbarians' (player 63), whose might no screen asks. The questions of
  ask1 found the store full every time (0 stored). With 5826's run (every major asked after every Update, Standard 0-200 and HUGE_0350
  350-400, equal) the Demographics, Who's Winning and city-state screens cannot part two copies in AI games. *Not shown:* a game with
  humans, where the turn's first read of a human's might could come later [I: the AI's diplomacy reads every major with a city in the
  turn change's Update]; it is a sync variable, so a question in such a window would be reported as a desync at once.
- **Found values: a fault [L].** 500 of the game's 678 stores came after a point between Updates where the store was empty (every major,
  113 of 120 turns): a question there stores that moment's values, and ask2 parts the game from turn 52. ask2 asks the AIs' own values,
  which the stock screens do not; the screens ask the local human's (a selected settler), so in a network game one machine stores a
  human's values and moves the shared multipliers while the other does not. The fault is the same mechanism as #13917's.

*The fix [C; fix layer (D429), both lines, local only until a pin batch takes it: x64 `1ac7537e9` on `e90b3913f`, i0 `38ea15ec8` on
`ce6d3ad3a`, patch id `2579ad66`, author the handle; `x64-1ac7537e9.patch`, `i0-38ea15ec8.patch`, `carry-row.txt`; `line_check_0986.py` OK
on both, no `#line` moves].* #13917's rule for the found values, in `CvPlayer.cpp` (+45 lines) and `CvPlayer.h` (+1):
- `CvPlayer::updatePlotFoundValues`: returns without storing (and without `ComputeFlavorMultipliers`) when `CvGame::IsGameCoreUpdate()` is false;
- `CvPlayer::getPlotFoundValue`: outside the update, with the store empty, returns the new `CvPlayer::getPlotFoundValueNoStore`;
- `CvPlayer::getPlotFoundValueNoStore` (new): the value `updatePlotFoundValues` would store for that one plot now (-1 for barbarians, minors
  without settlers and plots not revealed; the same ignored-yield plots), worked out with a copy of the settler evaluator, so the shared
  multipliers stay as they were. A full store stays as it is: a question after the game's own store reads it, as before.
- Orders of a human (`Response...`, outside the update; e.g. the first city's `NewCapitalFounded`) now read without storing: every machine
  handles an order at the same place, so they read the same. Cost: a question works out its plots alone (one map pass for the ignored
  plots per plot; `GetRecommendedFoundCityPlots` asks up to 256 plots, only while the store is empty). `HaveGoodSettlePlot` outside the
  update would cost a map pass per plot; no caller outside the update was found.

*Failing first, then the fix [L, laptop job `20261220-002729-555b`, 2026-12-20 00:30-00:34 EST, TB_GRANT #52111; `results/job2-standard-fix/`].*
The same Standard game to turn 120; the fix's probe DLL `d8101ef0` (`probe_5847.py` on `1ac7537e9`: its questions count as the
interface's, as 5826's `C5_5826_TAKE` did) asks one plot's value (the capital's) of every major between Updates, which on the pin fills the
whole store:

| Copy (against the pin not asked) | Statistics | Save |
|---|---|---|
| pin, asked | DIFFERENT from turn 52 | DIFFERENT |
| fix, not asked | IDENTICAL (96,896 rows) | EQUAL |
| **fix, asked** | **IDENTICAL** (0 stored by a question; the game's 678 stores, 500 after an empty point, as not asked) | **EQUAL** |
| saves both ways (D239): the pin's and the fix's turn-120 saves, each loaded by both DLLs, written at once and after 3 turns | | EQUAL, 0 bytes differ (all four) |

*HUGE_0350 350-370, the same five-way set [L, laptop job `20261220-010107-828c`, 2026-12-20 01:04-01:14 EST; `results/job3-huge/`]:* pin, might
asked between Updates: IDENTICAL (232,073 rows), save EQUAL (the store full every time; 20 of 553 game stores after an empty point, all the
barbarians'); pin, found values asked: **DIFFERENT from turn 358**, save DIFFERENT (100 of the game's 146 stores after an empty point, six
majors, every turn); fix not asked and **fix asked: IDENTICAL, EQUAL**; saves both ways (turn 370, loaded by both, at once and after 3 turns):
EQUAL, 4 of 4.

*D24 of the fix [L, workstation, SLOT #52110, 2026-12-20 00:27-00:43 EST; `results/d24-report.txt`]:* **PASS**, tiny and standard, parts 1-3, the
only exception `dll-version-string`: x64 fast `f1a6d500` (0 errors, narrowing 796, 0 new) in the pin layout's server `55b750d0` against the
i0 twin, x86 release without LTO `b2f90970`. Its direct plays equal batch 4's kept release plays (`C:/c5-64bit-work/5817/d24key`): tiny 36,853
and standard 386,888 rows IDENTICAL (`results/d24-vs-batch4.txt`): a game in which nobody asks does not change.

*Verdict.* Might: no moment met in AI games, no change (the 48.7 row stands, now measured with the empty-store count). Found values: a fault,
fixed on both lines, waiting for the next pin batch (it needs no new reference values). **Not verified:** a release build (LTO, PGO) and the
43-civ pair (the batch's gates); the live game with the EXE and a human's settler; a network game; the might's first read in a game with
humans (a sync variable: a question in a window would be reported as a desync at once, `mp-fault-causes.md` would get a row then); the cost
of `getPlotFoundValueNoStore` on a huge map while a settler is selected.

## 49. Beta 10's DLL pin batch 5: #13917, a unit's stored path, the boredom value over a save, the fork's #95 and the join data's answer (ticket 5845, 2026-12-19)

Evidence, scripts and the table of expected results written before the runs: `server/evidence/5845/` (`plan.md`; impl-5845, account A). The two branches are in the local
clone `C:/c5-64bit-work/5845/fork` until the MC pushes them (`handover.md`); the pin move is on the branch `task-5845-dll-batch5` and is merged only after that push.

**49.1 Branches [C, `clone_5845.sh`, `pick_5845.sh`, `pick.log`].** Every commit is a `git am` of the patch file its source ticket committed in this repository (author and author
date kept, committer the handle, no cherry-pick line, nothing folded: D429). Every patch id = its source's; `line_check_0986.py` OK on all nine touched files (the one `#line`
of `CvPlayer.cpp` set by 5826's own commit stays right with 5825 and 5828 after it); the two lines' changed lines are the same commit by commit (107 lines) once the x64
`#line` line and 5620's x64-only commits are left out. 5825's patch was made on `f3ecf56a4` and applies on `b44ba16e5` (git am -3, no conflict).

| Commit on x64 | Commit on i0 | Source | Change |
|---|---|---|---|
| `5c1b4eeb4` (JohnsterID), number `0de102628` | `c789c38ce` | 5826 (patch id `660d332d`), upstream #13917 | section 48 |
| `c597b610a` | `9fb5ec0a4` | 5825 (`0199f953`) | questions of the interface no longer replace a unit's stored path (`save-determinism.md` 2c) |
| `41e8c69c9` | `b1693a686` | 5828 (`42f00cbd` by `patch-id --stable`) | the boredom part of the tourism modifiers kept over a save (`save-determinism.md` 2d) |
| `f77e3a18e` (CIVITAS-John) | (x64 only) | 5620 (`34e88721`), VP64 pull request #95 | section 47 |
| `c3127d8e0` | (x64 only) | 5620, ours | the same clearing for a city that reaches or leaves full damage (47) |
| `e90b3913f` | `ce6d3ad3a` | 5836 (`93f43a0a`) | the join data answers false when the host does not run this DLL (`upstream-13894-mp-mods-menu.md` 4.3) |

| Branch (new, local) | Base | Head |
|---|---|---|
| `x64-0.1b10e-pins` | x64-0.1b10d-pins `b44ba16e5` | `e90b3913fd6e4bd83014187f71cf03d179b91192` (7 commits; Release-5.5-200-ge90b3913fd; fingerprint `73c31f7c...e97d` 511 files) |
| `i0-0.1b10e-pins` | i0-0.1b10d-pins `461a7ac0b` | `ce6d3ad3a09a45479fa6cf557f966f8b08320ee8` (4 commits; Release-5.5-135-gce6d3ad3a0; fingerprint `fe9aae81...dcc6` 486 files) |

Git and a git archive copy give the same fingerprint. `privacy_5845.sh`: no private identity, local path, internal id or owner name in the new commits. The `-ia` patch of
`461a7ac0b` applies on `ce6d3ad3a` unchanged (`iapatch.log`; kept as `tools/release/ia/ia-ce6d3ad3a.patch`).

**49.2 What may change a game.** None of the seven acts in a headless game that loads no save and asks the interface nothing: #13917 and 5825 act on questions of the interface,
5620's two only with mods whose promotions or units change a tile's cost, 5836 only in a network join, 5828 only after a load. So the plays of a new game must be IDENTICAL to batch 4's.

**49.3 Checks without a desk place [L, 2026-12-19, workstation].**
- 5836's join guard test (`test_join_guard_5836.py`, 5705's small host, x64 and x86, 22 and 43 majors; `guard.log`): 112 checks ok, 0 failed: a base-game host's data "ok" at the
  old pins, "refused" at both heads; VP64 hosts "ok" at both.
- The purity re-audit at `e90b3913f` (`purity.log`): 170 rows kept, 0 dropped; the new baseline against `b44ba16e5`'s: 170 identical in citations, callees and their
  definitions (33 with moved lines).

**49.4 Builds [L, workstation, below normal, jobs 4, one link at a time].** Every build 0 errors and 0 unresolved symbols; the x64 ones 796 narrowing sites (baseline 809, 0 new).

| Build | Result |
|---|---|
| x64 fast of `e90b3913f` (P1, GAP #51879, 17:34-17:37 EST, 121 s) | `2af953cfe139db5c46ab592ecb12527e66bba619279618886197af401c7b3e62` 13,938,176 B; "Release-5.5-200-ge90b3913fd Clean" |
| i0 debug of `ce6d3ad3a` (P1) | `c398a5f8...` 19,926,016 B; "Release-5.5-135-gce6d3ad3a0 Clean" |
| x64 pgo-instr (P2, LTO #51893, 17:51-17:57 EST, 360 s) | `57291a26b9f08f50f5ec0ba8928382f1ada52fc9c94131c6f59f801862a6fcc8` 31,880,192 B |
| i0 release of `ce6d3ad3a` (P2, 17:57-18:01 EST, 270 s) | `14243518ef01a81500113523086364f332d9fe84be62d5be15380bdf24ebcfe8` 12,168,704 B; laid out as `<pins_dir>/dlls/i0ship-ce6d3ad3`; "Release-5.5-135-gce6d3ad3a0 Clean" |
| i0 release, 43 civilizations (P2, 18:01-18:07 EST, 354 s) | `d5f40bd69c4f48d1afe6d249c3ec4742ce15cf89b3bcc1c9b2bf77bee4d6afe8` 12,139,008 B; `<pins_dir>/dlls/i0ship-ce6d3ad3-m43`; "...+m43 Copy" |
| i0 release with the `-ia` patch (P2, 18:08-18:12 EST, 299 s; not kept) | `455db7acbd96a10ed36050f25742ea9c8e8f7611215c4788b3c44e8da029978b` 12,485,120 B |

**49.5 PGO profile [L, P3, GAP, 17:59-18:01 EST, 95 s; `train.log`].** Retrained, not kept: 5835 found that a changed hot function loses its profile silently, and this batch changes
`CvPlayer`'s unit supply functions (#13917), the path functions the AI also calls (5825), `CvUnit::updateConditionalPromotions` and `CvCity::setDamage` (5620). On the pgo-instr DLL
`57291a26`, windows G (huge 350-355), L (200-210), S (standard 0-50), W (a save) and K (a save in blocks) all passed, 0 Lua errors. `vp64-e90b3913f.profdata` SHA-256
`3459fa0909ad4729c9251999e1e06d944b099b99f76b666bcd65e2c5b1fe9d2d`, 7,444,608 B, 30,228 functions, 65 of 70 `CvStreamSaveVisitor` functions with counts; kept as
`<pgo_dir>/vp64-e90b3913f.profdata`; its lines in `deps/dll.lock` and `tools/x64-dll/pgo/pgo.lock`. Private detail (`profile-privacy.log`): the known false findings only, no path or user.
Proxy model at the head (`model-report.txt`, `modeldiff.log`): interfaces, slot proof, policy table and generated runtime equal; lua.json and model.json differ in line
numbers and in two of 5825's bindings, `Player.GetRecommendedFoundCityPlots` and `Unit.GetMeleeAttackFromPlot`, which now call `CvPathFinder` instead of `CvUnit::GeneratePath`
(no longer a write into the unit); their class (getters) and the policy table are unchanged.

**49.6 The release DLLs [L, P4, LTO #51914, workstation, jobs 4].** The first link waited 18:13-18:4x EST in quietlock for another team's RULE A window (the place was open; the link itself
about 7 min, the recorded 2,107 s include the wait).

| Build | Result |
|---|---|
| **x64 release-pgo** of `e90b3913f` with `vp64-e90b3913f.profdata` | `6ff8bfc5fe6c020f67bae6e89e6a0ee579e4c33aeaa7ecb333e85721870027fe` 17,259,520 B; unmatched 0 of 30,228, every PGO diagnostic 0; "Release-5.5-200-ge90b3913fd Copy" |
| **x64 release-pgo, 43 civilizations** (18:49-18:55 EST, 405 s) | `b8bbb1d57248aedd697fddefcce6f99927e7e712ad0aa3ad7eba1e38c774ed1b` 17,313,280 B; unmatched 30 of 30,228 (0.1 %, threshold 1 %); "...+m43 Copy" |

Both 0 errors, 0 unresolved, 796 narrowing sites (0 new). Kept in `C:/c5-64bit-work/5845/deps-std` and `deps-m43` until the MC has merged the branch.

**49.7 Live, the x86 line [L, oldpc tb2-551 (VP 5.5.1, mods form), TB_GRANT #51920, 2026-12-19; `live_5845.sh x86`].** Job `20261219-185801-742e` (18:58-19:03 EST):
`addrspace_ab.py --order A --turns 2`, the batch's `-ia` release DLL `455db7ac` set into the copy's Community Patch mod by `provision.py set-dll`, `VP_MEMIMPORTS=0`: the save
`VP55-HUGE_0350-B` (written by an older pin) loaded in 117 s, two AI turns played (350 to 352), private bytes 1,778 then 1,838 MB, the game ended by the in-game exit (no crash, no box),
the copy put back by hash (its DLL `5B131612` back, 14 standard files equal, `verify --quick` 0). Lua.log: 112 lines `Runtime Error: Invalid instance!` (a Lua call on a unit object
deleted during the AI turn: the known class of issue 0314; not compared with the old pin here). Two lessons, each one failed job:
- the harness reaches the game only through the `-ia` build's `VPLuaExec`: with the plain release DLL `14243518` (job `20261219-182506-b339`) the game loaded the save and its in-game
  screens (Lua.log), but the job saw no Lua channel for 20 min, ended exit 3 and stopped the game by terminate; the copy was put back by the job.
- `addrspace_ab.py` and `product_path.py` take the DLL from the MODS form's Community Patch folder: on a modpack copy (`tb2-551mpk`, job `20261219-182127-e11f`) they end at the
  first step, the copy untouched.
A third job, cancelled while its game loaded, ended its game by the in-game exit with MemoryImports on: 0xC0000005 at the exit, no box (K24, the `-ia` DLL's unload); restored by
`restore_ab_5845.py` (job `20261219-185646-3f88`, the cancelled job's own backup, verify 0).

**49.8 Live, the x64 line [L, oldpc tb2-551, TB_GRANT #51920, job `20261219-190422-d1e5`, 19:05-19:10 EST; `live_5845.sh x64`].** `product_path.py` (D33 with the overlay, `ServerRenderer = 1`):
the batch's release-pgo DLL `6ff8bfc5` with the published 0.1b9h2 payload's server (`4e6962a4`), libraries, proxy and composite; `VP55-HUGE_0350-B` in game in 118 s, two AI turns (32.5 and
28.4 s), the server running to the end, the gated stop rc 0, the copy put back by hash (every entry equal). The composite's back buffer at the end (Visual Checks
`vc-20261219-190846-oldpc-4c57`, read by eye: turn 352, map, cities and panels drawn, a tech popup over them) passes; the window shot is black (offscreen). The job ends exit 5 for its LOUD count
only: 20 server.log lines "a Unit instance ... is no longer live ... (issue 0314)" (the same Lua call on a deleted unit as the x86 line's "Invalid instance!") and 2 composite `held_skip`
lines while the save loaded. Neither is new: earlier product-path runs of this save on older pins ended the same way, 20 issue-0314 lines in server.log (`cut-saves.md`, `../05-graphics-composition/city-renderer.md`).

**49.9 D24 of the release DLLs: PASS [L, P5, SLOT #51933 (override #51860), 18:56-19:17 EST, workstation, headless, VP 5.5.1 data, server.exe `01a5ccaf`; `d24-report.txt`].**
`run_d10.py --games tiny,standard,huge --jobs 2 --d18-x86 yes --d18-x64 yes`: the x64 release-pgo `6ff8bfc5` against the i0 release `14243518`, parts 1 to 3 (part 3: each DLL loads and
plays on the other's saves) pass for all three games; the only exception used is `dll-version-string`. Direct plays x86 = x64: 36,853 (tiny), 386,888 (standard) and 618,356 (huge) rows,
the values batch 4 set (45.6). Against batch 4's kept release plays (`C:/c5-64bit-work/5817/d24key`, release-pgo `299cd35a`): tiny and standard **IDENTICAL**, every table
(`cmpref-tiny.txt`, `cmpref-standard.txt`); huge has no kept play there, and its row count is batch 4's. So, as 49.2 says, nothing of the batch changes a new headless game; 5828 moves
no statistic of the huge game either (its save is older than the boredom value, 5828's own finding).

**49.10 43 civilizations, the release tests and the export check [L, P5, 2026-12-19 19:17-19:24 EST].** `run_d10.py --games large30` (30 majors, 100 turns, saves at turn 25) with the
43-civ builds `b8bbb1d5` (x64 release-pgo) and `d5f40bd6` (i0 release): **PASS**, parts 1 to 3, 355 s (`pair43-report.txt`). Pin tests (`test_pin_defaults`, `test_hi_coverage`,
`test_vp_release`, `test_iapatch`): 78 passed, 13 skipped, as at batch 4; `test_branches.py` 41 passed with the 200 rows (its committed-series case again after the change below);
the purity tests 19 passed (5.5) and 18 passed, 1 skipped (5.4.8). `tools/export/check.py`: PASS, after the carry list's test stopped naming the handle (the export check reads a
personal name there, as 5817 found; now `len(own) == 3` with the two contributors named).

**49.11 Not verified.** A network game (5836's own live proof covers the join message; this batch only carries its DLL half); the speed of the release DLL (no timing ran: the profile is
retrained, so its own functions have counts); a whole 43-civ game live; the old pin on the same live jobs (the LOUD classes are cited from earlier runs, not rerun); the fork push and the
merge into `master` (the MC's steps, `handover.md`).

## 50. #13918 (the city connection plot lists complete and sorted before a city's connection flag changes) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 5848, 2026-12-19)

Evidence and scripts: `server/evidence/5848/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13918 by JohnsterID (trusted, D358), open, not merged, one commit `482c67e2a`, +19 -6 in
`CvCityConnections.cpp`, read whole 2026-12-19. **VERDICT: take it, on both lines, in the next pin batch; do not wait for upstream's merge.** It mends a real yield fault, in our games rare
(one worked tile in 100 turns of two games), and changes no save format. The picks on beta 10's batch-4 heads: x64 `8240f43e5` (on `b44ba16e5`), i0 `9b21b3693` (on `461a7ac0b`), both clean;
patch id `fe3dcf79` = upstream's on both. The file has no `#line` line on either line, so no numbers commit (unlike 48). Nothing was sent upstream and nothing is pushed.

**What a player notices.** A worked tile with a road or railroad that lies on a city connection could keep a yield without its connection part (VP: production and gold) for the rest of a turn
in which a city of the same player gained its connection, or in which a plot's road connection changed while the railroad list was being rebuilt; that turn's production counted the lower number.
Nothing on the map looks different (49.3).

**49.1 The fault [C, read in `b44ba16e5`, `461a7ac0b` and in the pull request].** `CvCityConnections::UpdateRouteInfo` empties `m_plotsWithConnectionToCapital` and
`m_plotsWithIndustrialConnectionToCapital` (`PlotIndexStore` = `std::vector<int>`, read with `binary_search` by `IsPlotCityConnection` <- `CvPlot::IsCityConnection`, in the save) and fills them
from the shortest paths between connected cities. At its top every own city's flag is reset with `SetRouteToCapitalConnected(false, true)` (religion update suppressed).

| Moment in the pin | Lists | Who reads them |
|---|---|---|
| the capital's reach loop: `SetRouteToCapitalConnected(true, prevState)` for each city reached | both **empty** | a city that was not connected before: the flag flips, `UpdateReligion` -> `updateYield(true)` -> `updateYieldFast` of every workable plot -> `IsCityConnection`: every plot counts as not connected |
| after the path loops, the disconnected loop `SetRouteToCapitalConnected(false, !prevState)` | filled, unsorted | nobody: the flag is already false from the reset, so nothing is updated [C]. Upstream's text says a city that loses its connection does the same; in this code it does not |
| `CheckPlotRouteStateChanges(road)`: sorts the road list, `updateYield` of the plots whose road state changed | road sorted, **railroad unsorted** | those plots' railroad lookups (`IsCityConnection(p, true)`) |
| `CheckPlotRouteStateChanges(railroad)`: sorts, updates the changed plots | both sorted | |

Only plots whose connection state changed are updated again at the end, so a plot read wrongly whose state did not change keeps the wrong yield until its city's yields are updated again.
The take sorts both lists and only then sets the flags of the connected cities: every lookup inside `UpdateRouteInfo` then reads the finished lists (the take's probe: no lookup on an unsorted list).

**49.2 Measured [L, workstation, headless x64, VP 5.5.1, 2026-12-19 19:40-19:54 EST, SLOT #51949; `cmp.txt`, `counts.txt`].** Arms: pin = the kept release-pgo DLL of `b44ba16e5` (`299cd35a`),
take = x64 fast `8240f43e5` (`b6d4aa33`), and the two with `probe_5848.py`'s counters (scratch, never carried: `56d4559c` pin, `a37e87b5` take); server `a820c678` (release, lock source `b44ba16e5`).
The probe records every lookup between the lists' clear and the end of `UpdateRouteInfo`, judges it against the finished lists, and for a wrong answer on a plot whose state did not change
("kept") compares the plot's stored yields with `CvPlot::calculateYield` ("stale").

| Game | Pin: lookups in the window (on an empty list / unsorted) | Pin: kept wrong / stale plots | Take: on an unsorted list / stale | Pin against take |
|---|---|---|---|---|
| Standard fixed seed 0 -> 200 | 25,872 (19,428 / 96) | 24 / **0** | 0 / 0 | statistics IDENTICAL (386,888 rows), last save EQUAL but the GUIDs |
| HUGE_0350 350 -> 400 | 53,292 (15,096 / 2,052) | 48 / **1**: turn 397, player 2, a worked tile (106,56) 2 production and 2 gold short | 0 / 0 | statistics IDENTICAL (618,356 rows), last save **3 bytes** apart |

- Controls: each probe build plays its own arm's game exactly (last saves EQUAL, pin and take, both games). "Empty" includes lists that are empty when finished too (a player with one
  city, city-states), and "wrong" over-counts: the probe records the lookups of every player's lists while one player's lists are rebuilt and judges them against that player's [C, the probe's
  code]; "stale" is a direct comparison and does not depend on it.
- The one stale tile came from the unsorted railroad list (turn 397 is in the industrial era; that rebuild had 24 lookups on an unsorted list and none on an empty one), not from a newly
  connected city. Its effect in the save at turn 400 [I, the bytes read, not the field names]: two stored numbers are 230 lower in the pin (1,711,515 / 1,711,745 and 1,794 / 2,024: a
  production store in hundredths, i.e. the 2 production times the city's 115 %); the plot's own stored yields are equal again by then; no other byte differs, no statistics row.
- So: the fault is real and the take removes it; in these two games it changed one turn of one city's production and no decision by turn 400. Upstream's own test games (120 turns, other
  maps) found 2-4 such tiles per game; ours are AI games on fixed inputs, fewer cities gain a connection late.

**49.3 Our road drawing does not see the rebuild [C].** The server's road network (5840's step, `render/src/extras/roads.cpp`) reads only the feed's plot table. A plot's connection state
reaches that table in exactly two ways: the route state the DLL hands to `GameplayPlotStateChange` (`server/src/remote/srv_remote_feed.cpp` `OnPlotStateChange`; route state 6/7 =
`IsCityConnection()` of the plot's owner) and, with `[Extras] RoadConnectionAnyOwner`, `ICvPlot1::IsTradeRoute(p)` for every slot, asked in the same handler and in
`RetakeConnectionAnyOwner`. The DLL sends `GameplayPlotStateChange` only from `CvPlot::updateLayout`, which only `CvMap::updateLayout` calls, which only the EXE's `ICvMap1::UpdateLayout` pass
(and the load-screen layout) runs; nothing in `UpdateRouteInfo` calls it: `CheckPlotRouteStateChanges` only sets the layout flag. `UpdateRouteInfo` runs inside the game's update
(`CvPlayer` 34542, the builder AI's `GetPlotsToConnect` when dirty, the world builder loader). The EXE's layout pass runs between updates (engine-contract.md 2 [M]), and in VP64 its call
takes the server's core lock, which the core channel holds through `Update` (proxy-design.md 43) [I for the lock order of this exact call]. So the renderer reads the lists only when they
are finished, on the pin and on the take alike; no roads_test.cpp case is needed. If a layout pass ever did run inside the rebuild, #13918 would not help: the clear and the filling happen in
both forms.

**49.4 D24 and saves [L].** Saves (D239): the huge games' last saves (turn 400) of pin and take, each loaded by both DLLs: written again at once equal byte for byte, after 3 turns equal byte for
byte (D239 holds; the change adds no saved field). **D24 PASS** (workstation, headless, 19:53-20:28 EST, SLOT #51949, `d24-report.txt`), tiny, standard and huge, parts 1 to 3, the only
exception `dll-version-string`: x64 fast `b6d4aa33` of `8240f43e5` (0 errors, narrowing 796 sites, 0 new, 0 unresolved) against the i0 release without LTO `3ffa6776` of `9b21b3693`; direct
play x86 against x64 identical: 36,853, 386,888 and 618,356 rows. Its Standard and huge x64 plays equal this ticket's take plays (statistics), so they too equal the pin's statistics (49.2).

**49.5 Verdict for the batch.** Take it on both lines in the next pin batch (after 5845's batch 5), layer fixes, upstream's commit under its author; carry row text `server/evidence/5848/carry-row.txt`.
No new reference values are needed for D24-style statistics in these two games; a save written at turn 400 of HUGE_0350 differs in two production stores (49.2).

**49.6 Not verified.** A release build (LTO, PGO) and the 43-civ pair (the batch's gates); the live game with the EXE (the picture: 49.3 is by reading); a network game (upstream: a LAN game, no
desync); a game in which a city gains its connection while railroads exist, made on purpose. If upstream merges or changes #13918 first, take that form and compare patch ids.

## 51. #13925 (an AI's memory of a human's accepted deal written on every machine) for both VP 5.5.1 pin lines (ticket 5854, 2026-12-19; second form ticket 5900, 2026-12-21: 51.9-51.12)

Evidence and scripts: `server/evidence/5854/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13925 by JohnsterID (trusted, D358), open, not merged, one commit `0cdace164`
(authored 2026-12-14), +24 -32 in `CvDealAI.cpp` (only `CvDealAI::DoAcceptedDeal`), read whole 2026-12-19. The picks on beta 10's batch-5 heads (the lock's pins): x64 `280424b54` on
`e90b3913f`, i0 `852665fca` on `ce6d3ad3a`, both clean, patch id `6963713c` = upstream's on both. The pins' `CvDealAI.cpp` is upstream's parent's file byte for byte (blob `f91a365b` on
both lines and in upstream's parent) [C]; the file has no `#line` line, so no numbers commit. Nothing was sent upstream and nothing is pushed.

**51.1 The fault [C, read in `e90b3913f`; line numbers of that tree].** A human's offer to an AI goes `CvDealAI::DoHumanOfferDealToThisAI` (171, on the offering human's machine only:
the EXE calls it from the trade screen) -> `gDLL->sendNetDealAccepted(from, ai, deal, iDealValue, iValueImOffering, iValueTheyreOffering)` (231) -> the EXE's net message -> on
EVERY machine the EXE calls `ICvDealAI1::DoAcceptedDeal` (`CvDllDealAI.cpp` 96) -> `CvDealAI::DoAcceptedDeal` (297). VP64 sees the same chain in single player [L, earlier tickets:
`proxy-design.md` 26.3-26.5 (0322, 0344): one `sendNetDealAccepted`, one `ICvDealAI1::DoAcceptedDeal`]. In the pin, inside `DoAcceptedDeal`, every memory write is under
`if (GC.getGame().getActivePlayer() == eFromPlayer)` (339), so it runs only on the machine of the human who made the deal:

| Written only on the maker's machine (pin) | Field (saved? / in the sync checksum?) | Read by |
|---|---|---|
| `ChangeRecentTradeValue(from, value/5)` generous (381) or `value/10` acceptable (389) | `CvDiplomacyAI::m_aiTradeValue` (saved, `CvDiplomacyAI.cpp` 497 / no) | `GetRecentTradeScore` (46931) -> the AI's opinion of the player -> approach -> the AI's own decisions, which every machine computes |
| `ChangeRecentAssistValue(from, value/2)` when the AI requested (358) | `m_aiAssistValue` (saved, 499 / no) | `GetRecentAssistScore`, opinion. NOT reachable through this chain in the pin or in the take: `DoHumanOfferDealToThisAI` sets the deal's requesting player to NO_PLAYER (203) before it copies the deal it sends (221), so `kDeal.GetRequestingPlayer()` is never the AI here |
| `SetOfferingGift(from, false)` + `SetOfferedGift(from, true)` (365-367) | `m_abOfferingGift`, `m_abOfferedGift` (saved, 694-695 / no) | `GetDealValue` (848: returns 1 for any deal with that player while the mark is set), `IsDealWithHumanAcceptable` (619) |

`CvGame::calculateSyncChecksum` (`CvGame.cpp` 10376) covers the random seeds, cities, population, plots, areas, and per player score, population, land, gold, power, cities, units, yields,
improvements, building and unit class counts and unit positions; none of the four fields [C]. The `offering a gift` mark is also cleared on the maker's machine alone before the send
(`DoHumanOfferDealToThisAI` 205-208), and on all machines only at the AI's next contact round (`DoContactPlayer` 35670, `DoMakeDemand` 36964, `GetPlayerDemandValueScore` 27591).
So in a network game: the maker's machine raises the AI's trade memory of that player, the others do not; another machine keeps `IsOfferingGift` set until the AI's next contact round,
and its `GetDealValue` for that pair answers 1 meanwhile [C; I: how often an AI-turn decision reads that pair's deal value inside that window]. The values enter the save, so a resync
or a join copies the HOST's values: the deals of non-host players are then forgotten on every machine [C, from the save path; not run]. The opinion feeds the AI's approach, and the
AI's turn runs on every machine, so a different opinion can become a different AI action (a deal, a war, a denouncement) and then a real difference of gold or units [I].

**51.2 What the take changes [C].** At the top of the human branch, before the cached peace value is read, on every machine: `SetOfferingGift(from, false)`; if the deal's requesting
player is the AI, assist value `value/2` (dead, as above); else, if the AI is not the demanding player and the deal's peace treaty type is at most `PEACE_TREATY_WHITE_PEACE`, trade value
`value/5` when `value >= 100` or `theyOffer >= 2 * imOffer`, else `value/10` when `value > 0`. The inputs are only the deal (its fields are in the net message: `CvDealClasses.cpp`
4053-4064 serialise peace treaty type, surrendering, demanding and requesting player) and the three values sent with it. The `PLEASED` branch (`SetOfferedGift(true)`) is removed; the
text choice and the leader's reply stay on the maker's machine. `m_abOfferedGift` is now never set true anywhere [C: 365-367 was its only writer].

**51.3 A single-player difference of the FIRST form, against the PR's "none in single player" [C].** (Corrected 2026-12-21, 5900: the second form b341cfd59 removes it, 51.9-51.10; this paragraph describes the first form, which batch 6 carries.) The pin decides "no trade memory for a peace with a surrender in play" by the AI's
`CvDealAI::m_iCachedValueOfPeaceWithHuman` (not saved; set only on the human's machine when a surrender is in play: `DoTradeScreenOpened` 6147 when the human opens the trade screen at
war, and the AI's peace offer when it is not equalizing; reset by `DoTradeScreenClosed` 6224): when it is not 0, `DoAcceptedDeal` (311-337) sets the three values to 0 (334-336), and the trade
branch then adds `0`. The take decides it by the deal's peace treaty type instead. The two disagree when a surrender is in play but the accepted deal does not carry a surrender type:
a peace the human builds by hand carries `NO_PEACE_TREATY_TYPE` after `CvDeal::ClearItems` (`CvDealClasses.cpp` 205-220; `TradeLogic.lua` clears the deal for a new one) or
`PEACE_TREATY_WHITE_PEACE` (`DoTradeScreenOpened` 6218 starts the scratch deal so; Lua has no setter for the type). Only the AI's own peace offer and "what would make this work"
(the equalizing path, 5020-5070) set a surrender type. So: at war, a surrender in play, the human pays the AI (gold, cities) in a peace deal built by hand, and the AI accepts:
pin, no trade memory; take, `value/5` (or `/10`) trade memory, so the AI likes the human more (opinion weight up to `OPINION_WEIGHT_TRADE_MAX`, -60, by the share of the maximum).
The reverse case (a surrender type on the deal with a cache of 0) gives the pin trade memory and the take none [I: no path found that makes it]. Measured with a scratch hook: 51.5.

**51.4 AI games: equal to the pin [L, workstation, headless x64, VP 5.5.1, 2026-12-19, SLOT #52046 (START #52052); `cmp.txt`].** Arms with the same fast configuration (no
LTO), so they differ only by the commit: pin = x64 fast of `e90b3913f` (`b61d6f23`, built here; 5845's fast build of the same commit is `2af953cf`, the same size, another folder),
take = x64 fast of `280424b54` (`147b6ee9`); server `01a5ccaf` (5845's). As 51.1 says, the changed block runs only after a human's trade-screen deal, so an AI game cannot differ [C];
the plays confirm the builds: Standard fixed seed 0 -> 200 statistics IDENTICAL (386,888 rows), last save EQUAL but the GUIDs of a new game; HUGE_0350 350 -> 400 statistics IDENTICAL
(618,356 rows), last save body EQUAL byte for byte. **Saves both ways** (D239): the huge games' turn-400 saves of pin and take, each loaded by both DLLs: written again at once EQUAL,
after 3 turns EQUAL (the change adds no saved field).

**51.5 The single-player case, called directly [L, workstation, headless, GAP #52066 (START #52067), 22:38-22:44 EST; `probe-out.txt`].** `probe_5854.py` puts the same scratch
hook into a tree of the pin and of the take (never carried): `Game.Test5854` sets the AI's cached peace value and its gift mark, builds a deal with the given peace treaty type, and calls
`DoAcceptedDeal` with a flag that makes the deal maker count as human and as the active player, as on the maker's own machine in single player. `probe_5854.lua` runs once after
loading HUGE_0350 (turn 350, 7 majors; from = player 0, a different AI per case; value 300 to the AI, 0 offered by it, 300 by the other side). Builds: pin hook `a7df7c18`, take hook
`801349ef`. Trade memory before -> after:

| Case | Pin | Take |
|---|---|---|
| A plain gift (no type, no cache) | 280 -> 300 (the maximum) | 280 -> 300 |
| **B white peace while a surrender is in play (cache 500)** | 0 -> **0** | 0 -> **60** |
| **C no type while a surrender is in play (cache 500)** | 0 -> **0** | 0 -> **60** |
| D surrender type with the cache | 250 -> 250 | 250 -> 250 |
| E surrender type without the cache | 59 -> **119** | 59 -> **59** |
| F the gift mark set (not reachable through the trade screen: 51.1) | 0 -> 0, `OfferedGift` set | 0 -> 60, both marks clear |

So 51.3 holds as read: B and C are the single-player change (a hand-built peace that pays the AI while a surrender is in play is now remembered as a trade of `value/5`); E is the
reverse, for which no path was found. Assist values did not move in any case (the branch needs the requesting player, 51.1). A seventh case (`value/10`, acceptable) did not run: the save
has only 7 majors.

**51.6 D24 of the take: PASS [L, workstation, headless, SLOT #52046, 21:55-22:29 EST, `d24-report.txt`].** `run_d10.py --games tiny,standard,huge --jobs 2 --d18-x86 yes --d18-x64 yes`:
x64 fast `147b6ee9` of `280424b54` against the i0 release without LTO `e1c0a0f1` of `852665fca`, parts 1 to 3 pass for all three games, the only exception used `dll-version-string`;
direct plays x86 = x64: 36,853, 386,888 and 618,356 rows (batch 4's and 5's values, 45.6, 49.9). Its standard and huge x64 plays equal this ticket's take plays (statistics), so they equal the
pin's too (51.4).

**51.7 Verdict for the batch (first form; replaced 2026-12-21 by 51.12, the second form).** Take it on both lines in the next pin batch, layer fixes, upstream's commit under its author; carry row text `server/evidence/5854/carry-row.txt`. It removes a
real hidden difference between machines (MP14) and changes no AI game and no save. The owner or the MC should know of 51.3 first: in single player a hand-built peace that pays an AI
while a surrender is in play now raises the AI's trade memory, where the pin gave none. That is the one behaviour change; it is upstream's, and nothing goes upstream unless asked (D344).

**51.8 Not verified.** A release build (LTO, PGO) and the 43-civ pair (the batch's gates); the live game with the EXE (the trade screen, the leader's reply: unchanged by reading); a
network game, VP64 pair or otherwise (upstream ran a LAN game; ours would need a scripted trade in `tools/mp/pair`, 51.1); a real hand-built surrender peace in a live single-player game
(51.5 calls the function directly with the inputs such a deal gives it). If upstream merges or changes #13925 first, take that form and compare patch ids.

**51.9 The second form (ticket 5900, 2026-12-21) [C, git in the own clone `C:/c5-64bit-work/5900/fork`; no alternate, nothing pushed].** JohnsterID force-pushed #13925
on 2026-12-21 01:56 UTC after the owner's question on the surrender case (51.3): head `b341cfd59`, one commit, the same parent `1301e9ec5`, the same author date
(2026-12-14 19:51:25 +1100), +32 -32 in `CvDealAI.cpp`, patch id `1ddcce4c` (the first form `0cdace164` and batch 6's picks x64 `b29c39a97` / `280424b54`, i0
`09b8bcc35` / `852665fca`: `6963713c`). **Every changed line against the first form**: 8 lines added in `CvDealAI::DoHumanOfferDealToThisAI`, in the branch for a
human maker, after `iValueTheyreOffering` is read and before `gDLL->sendNetDealAccepted` (new file lines 231-238): a two-line comment and
`if (GetCachedValueOfPeaceWithHuman() != 0) { iDealValue = 0; iValueImOffering = 0; iValueTheyreOffering = 0; }`. `DoAcceptedDeal` is byte for byte the first
form's (its peace-type test of 51.2 stays). The message's second paragraph is rewritten ("A deal made while the trade screen holds the value of a surrender still
gives no trade or assist value ... that machine now sends the deal's values as 0 ... This covers a peace the player writes by hand during such a war as well as a
surrender"). So the cache that only the maker's machine holds (51.3) now decides on that machine, before the send, and every machine receives 0 and adds 0.
In the maker's own `DoAcceptedDeal` the cache block still runs (the cache is still set there) and resets the values to 0 as before; the leader's text was already
always "generous" there (`0 >= 0 * 2` after that reset, in the pin as in both forms), so the text does not change [C].
The pins' `CvDealAI.cpp` (x64 `90095357a`, i0 `09b8bcc35`) is the first form's blob `ceb50c4e`; no x64 row after `b29c39a97` touches the file (`90095357a` is the
only later commit) [C]. **The picks**, at batch 6's own places: x64 `83418ac2f` on `ef85d56b4` (`b29c39a97`'s parent), i0 `222c51bbd` on `2fe1e0fd9`
(`09b8bcc35`'s parent), both clean, patch id `1ddcce4c`, result blob `5ef92591` = upstream's; bundles and patches `server/evidence/5900/` (README).

**51.10 The single-player cases through the sender [L, workstation, headless x64 fast, VP 5.5.1, SLOT #54077 (START #54082), 2026-12-21 03:37 EST; `probe-out.txt`].**
5854's hook called `DoAcceptedDeal` directly, which cannot see the second form (its change is in the sender). `probe_5900.py` keeps that entry (mode 0) and adds
mode 1: `DoHumanOfferDealToThisAI`'s accepted branch with the deal and the three values given, the maker counted as human, and the send replaced by the
`DoAcceptedDeal` call every machine makes on receipt; the hook puts the AI's values back after each call, so both modes start from the same state. Three arms on the
present pin, each with the hook (never carried): pre-PR `x64-arm-pre` `019924e3c` (the pin without #13925, `e7b08efa`), first form = the pin `90095357a` (`9e80b2ab`),
second form `x64-arm-new` `6aa53705c` (`5a01ccd6`); server `55b750d0`. HUGE_0350, from = player 0, value 300 to the AI, 0 offered by it, 300 by the other side unless
named. Trade memory change, mode 1 (mode 0 where it differs):

| Case | Pre-PR | First form (the pin) | Second form |
|---|---|---|---|
| A plain gift | +20 (to the maximum 300) | +20 | +20 |
| **B white peace while a surrender is in play (cache 500)** | **+0** | +60 | **+0** (mode 0: +60) |
| **C no type while a surrender is in play (cache 500)** | **+0** | +60 | **+0** (mode 0: +60) |
| D surrender type with the cache | +0 | +0 | +0 |
| E surrender type without the cache (51.3's reverse case) | **+60** | +0 | +0 |
| F the gift mark set | +60, both marks clear (mode 0: +0, `OfferedGift` set) | +60 | +60 |
| G acceptable (40; 100 offered by the AI, 140 by the other) | +4 | +4 | +4 |
| **H JohnsterID's case: a hand-made white peace worth 90 to the AI, cache -500** | **+0** | **+18** | **+0** (mode 0: +18) |

So through the real path the second form gives the pre-PR result in every case that the trade screen can make (A, B, C, D, F, G, H). H gives JohnsterID's numbers
(0 before the PR, 18 with the first form, 0 now; his deal: 140 Gold at war with an AI that would take only a surrender). F confirms 51.1 by run: through the sender
the pre-PR pin also clears the gift mark before `DoAcceptedDeal`, so its `PLEASED` branch never ran. Assist values did not move in any case.
**E is the one case where the second form still differs from the pre-PR pin** (as the first form does): a deal carrying a surrender type while the AI's cache is 0.
Why no path is known [C, the trade code of `b341cfd59`]: only the AI's own peace offer and "what would make this work" set a surrender type on a deal with a human
(`DoAddItemsToDealForPeaceTreaty` callers, 5040-5069), and the trade screen starts the player's deal as a white peace (`DoTradeScreenOpened` 6218); the equalizing
path sets the type only when `GetTreatyWillingToOffer` or `...ToAccept` is above white peace, the same test under which `DoTradeScreenOpened` set the cache on opening
the screen. A cache of 0 there would need the surrender deal's value to be exactly 0, or the willingness to change while the screen is open [I: not seen].

**51.11 AI games and D24 [L, workstation, headless x64, VP 5.5.1, SLOT #54077, 2026-12-21 03:37-03:42 EST; `cmp.txt`, `d24-report.txt`].** Arms with the same fast
configuration (no LTO, `build.py --unlocked --config fast --shorten --stubs keep/pins-5.5/deps-x64-release/stubs`): pin = 5876's fast build of `90095357a`
(`a4b61094`; `build.py` unchanged since), new = `6aa53705c` (`dadc9d68`, GAP #54076, 03:27-03:29); server `55b750d0`. The changed lines run only after a human's
trade-screen deal [C]; the plays confirm the builds: Standard fixed seed 0 -> 200 statistics IDENTICAL (383,859 rows; 139 and 138 s), last save body EQUAL
(22,145,022 bytes, 0 differ beside the two GUIDs of a new game). **D24 tiny: PASS** (`run_d10.py --games tiny --allow-subset --jobs 2 --d18-x86 yes --d18-x64 yes`,
x64 `dadc9d68` against the i0 pick's release build without LTO `8748e1cb` of `222c51bbd`, 103 s): parts 1 to 3 pass, the only exception used
`dll-version-string`; direct plays x86 = x64 36,853 rows (batch 5's value, 51.6). No saved field changes (as 51.4), so saves load both ways as there; not run again.

**51.12 Verdict for the next pin batch (replaces 51.7).** Take the second form on both lines: the picks of 51.9 replace batch 6's `b29c39a97` (x64) and `09b8bcc35` (i0)
at the same places, upstream's commit under its author; the carry row keeps class `fix` and takes layer `fix` (column 7; the MC, #54101 on 5900, 2026-12-21: an open upstream PR is
not in upstream's history, so it is no upstream-layer commit; when upstream merges #13925 the next rebuild finds it there and drops our row by its own check; replaced: "the layer batch 6 gave it, `upstream`"), with its new hash and the row text of `server/evidence/5900/carry-row.txt`.
It keeps the multiplayer fix (MP14) and removes 51.3's single-player difference in every case the trade screen can make; the only remaining difference from the
pre-PR pin is the unreached case E. No AI game and no save changes. Not verified (as 51.8): a release build and the 43-civ pair, the live trade screen with the EXE, a
network game (JohnsterID reports a LAN game in which both machines agreed). Nothing was sent upstream or commented there.

## 52. #13927 (a World Congress name over 127 bytes): the EXE overwrites its own return address; the DLL half only refuses a 128-byte name (ticket 5855, 2026-12-20)

Evidence and scripts: `server/evidence/5855/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13927 by JohnsterID (trusted, D358), open, not merged, one commit `857074d6e`
(authored 2026-12-20 03:01Z, parent `1301e9ec5`), read whole 2026-12-20: +5 in each `LeagueOverview.lua` (`(1) Community Patch` and `(2) Vox Populi`, `Core Files/Overrides`), +2 -2 in
`CvReligionClasses.cpp` (`FoundReligion`, `CanFoundReligion`) and in `CvVotingClasses.cpp` (`CvLeague::DoChangeCustomName`). The picks on beta 10's batch-5 heads (the lock's pins): x64
`3ad63fadb` on `e90b3913f`, i0 `323ee120d` on `ce6d3ad3a`, both clean, patch id `d6f53892` = upstream's on both (the whole commit, Lua included: the fork carries those files, VP64 does
not ship them, 52.4). The two Lua files of both pins are upstream's parent's byte for byte (blobs `39bf171d`, `e2011706`); `CvVotingClasses.cpp` is the same blob on both lines (`f0f14fff`),
not upstream's parent's (`04d530c4`; the changed lines are the same). The x64 `CvReligionClasses.cpp` has four `#line` lines after line 6695; the change replaces lines in place, so
`line_check_0986.py` is OK on both files of both lines and no numbers commit is needed. Nothing was sent upstream and nothing is pushed. Marks: `[C]` source or Ghidra read, `[L]` run.

**52.1 The sending side is the EXE, and it overwrites its own stack [C, headless Ghidra read of EXE build 4390913, project copy; nothing of it committed (D83)].**
`Network.SendLeagueEditName(league, player, name)` is the EXE's own Lua function (0x6FF820, registered under that name next to the string at 0xA6CC7C): `luaL_checkinteger` 1 and 2,
`lua_tolstring` 3, then a call through the engine utility object's vtable slot 241 (+0x3C4; vtable 0x9EA718, slot 241 = 0x57D160, the same slot the DLL interface calls
`ICvEngineUtility3::SendLeagueEditName`; the call returns to 0x6FF861). No length check anywhere on the way. 0x57D160 reserves 0xB8 = 184 bytes of stack (`SUB ESP,0xB8`, no saved
register, no stack cookie) and builds the net message there with 0x508D50: base header (type 0x99) at +0x00..+0x2F, league +0x30, player +0x34, **name `char[0x80]` at +0x38..+0xB7**,
`memset` 0x80, then a byte copy up to and including the terminator with no bound. The name field is the last thing in the object and the object is the whole frame, so byte 128 of the
copy (the terminator of a 128-byte name, or byte 129 of a longer one) lands on 0x57D160's **return address**; longer names go on over its three arguments and into the Lua binding's frame.
The message is then sent (0x5E88C0) and 0x57D160 returns (`RET 0xC`) through the overwritten address. A 128-byte name zeroes the address's low byte (0x6FF861 -> 0x6FF800, the middle
of an instruction of the function before: `FE FF ...`, an invalid opcode in this build); 129 bytes or more put name bytes there (Korean UTF-8 gives addresses like 0x9CED959C).
So **every name of 128 bytes or more corrupts the sender's stack in the EXE**, on the machine of the player who pressed OK, after the message has left. What then happens depends on the
build's addresses and on what was overwritten: upstream's table (DX11 and DX9 swap between "crash" and "error, old name kept" at 128 and 129 bytes) fits this [I: the per-build outcome
was not run here; the newer EXE build 26577625 was not read].
The message's serialisers (vtable 0xA8FEF8: write 0x4CA060, read 0x439C10) send and receive exactly the 0x80 bytes of the field, so the copy that the receiving machines execute
(0x423290 calls `ICvNetMessageHandler3::ResponseLeagueEditName`, slot 60, with `this+0x38`) holds 128 non-zero bytes and **no terminator inside the object**: the DLL's `strlen` reads on
past the 184-byte object into whatever follows it, so it sees **128 bytes or more** for every over-long name [C for the field and the serialisers; I for what follows the object]. Its
trailing bytes come from that machine's memory, so machines can see different strings.

**52.2 The receiving side is the DLL [C, `e90b3913f`].** `CvDllNetMessageHandler::ResponseLeagueEditName` (636) -> `CvLeague::DoChangeCustomName` (`CvVotingClasses.cpp` 2293-2304):
`ASSERT(strlen <= sizeof(m_szCustomName))` then `if (strlen <= 128) strcpy_s(m_szCustomName /* char[128] */, name)`. A name of more than 128 bytes fails the `ASSERT` (in VP's 32-bit
release DLL `VPRELEASE_ERRORMSG` makes it the box "An error in the code has occurred ...", `CvGameCoreUtils.cpp` 365) and is refused: that is upstream's "error message and old name kept".
A name of exactly 128 bytes passes both and `strcpy_s` finds no room for the terminator: the CRT's invalid-parameter path, a fail-fast end of the process (0xC0000409, as in
`farm-fields-layout.md` 14.4) [C by the CRT's contract; L in 52.5]. The religion pair is the same pattern (`CvReligionClasses.cpp` 1311 and 1515, `char m_szCustomName[128]`), reached from
`Game.FoundReligion` (Lua, `CvLuaGame.cpp` 3161, no length check) and from `ResponseFoundReligion` (405); the choose-religion popup's box is `MaxLength="16"` (BNW's
`ChooseReligionPopup.xml`, no VP override), at most 64 bytes, so only a mod's script reaches 128. The take changes the four `<=` to `<` (and the `ASSERT`): a 128-byte name is refused like
a longer one.
In VP64's x64 DLL the box never shows: `ReadCrashOptOuts` sets the popup opt-out for every `VP_OUT_OF_PROCESS` build (`CvGlobals.cpp` 2413; `tools/x64-dll/build.py` defines
`VP_OUT_OF_PROCESS` for every configuration), so the failed `ASSERT` is only a `CvAssert.log` line and is ignored for the session [C]. The x64 DLL's 128-byte `strcpy_s` ends the server
(fail fast: no filter sees it, `error-report-exe-crash.md` 10.2), which VP64 shows as the D118 popup. The proxy passes the string on as it finds it (`str` codec: `w.str()` takes `strlen`
of the EXE's buffer, `proxy/gen/gen_proxy.py` 186), so the server sees the same over-read string as an in-process DLL would.

**52.3 What each half stops.**

| Name length (bytes) | Sender's EXE (every build, every DLL) | Receiving DLL, pin | Receiving DLL, take |
|---|---|---|---|
| up to 127 | fine | taken | taken |
| 128 or more | return address overwritten (52.1): the crash upstream sees | sees 128+ bytes (52.1); exactly 128: fail fast (VP64: server death, D118 popup); more: refused (stock: the box; VP64: a log line) | refused (stock: the box; VP64: a log line) |

So the **DLL half alone stops neither the crash nor, in the stock 32-bit game, the error box**: the crash is the sender's EXE and the box is the DLL's own `ASSERT`, which the take keeps
(and now also fires at 128). What the DLL half removes is the receiver's fail fast when exactly 128 bytes arrive (a name of 128 bytes or more whose 129th byte in the receiver's memory
is 0), and the religion fail fast for a mod's 128-byte name. **Only a check before the EXE's copy stops the crash**: upstream's Lua trim (`while #name > 127`, whole characters off the end
through `Locale.Substring`/`Locale.Length`) is exactly the right bound, 127 bytes plus the terminator fill the 128-byte field.

**52.4 What VP64 ships [C].** VP64 ships the DLL; `LeagueOverview.lua` reaches players only through VP's own modpack (a VP release that contains #13927) unless VP64 lays it.
`(2) Vox Populi`'s copy is the one in effect with VP (EUI has no `LeagueOverview` of its own: neither the fork's `(3a)` folder nor the game's `UI_bc1`); `(1) Community Patch`'s with CP
alone; BNW's own `Assets/DLC/Expansion2/UI/InGame/Popups/LeagueOverview.xml` has the same `MaxLength="48"` box, so the stock game has the fault too. The routes by which VP64 itself
could stop a name of 128 bytes or more before the EXE copies it (none built; the MC asked for the list, 2026-12-20): see `research/06-tooling-and-workflows/known-crash-causes.md` K88.

**52.5 The DLL half, called directly [L, workstation, headless, SLOT #52137, 2026-12-20 01:50-01:51 EST; `probe-out.txt`].** `probe_5855.py` puts a scratch hook into a tree of
the pin and of the take (never carried): `Game.Test5855(name)` has the active league's host rename it through `DoChangeCustomName`, as `ResponseLeagueEditName` would with what the EXE
delivers, and returns the league's name afterwards. `probe_5855.lua` ran once after loading HUGE_0350 (turn 350, the World Congress hosted by player 4, not in session). x64 fast builds:
pin hook `f691c008`, take hook `bfe75789`; server `55b750d0` (the lock's release layout).

| Name sent (UTF-8 bytes) | Pin | Take |
|---|---|---|
| 10 Latin | taken | taken |
| 42 Korean + 1 Latin = 127 | taken | taken |
| 43 Korean = 129 | refused (127-byte name kept) | refused |
| 48 Korean = 144 | refused | refused |
| 42 Korean + 2 Latin = 128 | **the server ends: exit 0xC0000409 (3221226505)**, 5.1 s after the load, no result line | refused, the game plays its turn (`result: passed`) |

So 52.2 holds as read: the pin's DLL ends its process on exactly 128 bytes, the take refuses it. No `ASSERT` box in either (x64, out of process; the runs log nothing to `CvAssert.log`
at `--dll-log-flags 0`).

**52.6 The religion messages have the same EXE copy [C, the same Ghidra read].** Engine utility slots 25 (`SendFoundReligion`, 0x501BE0, a 208-byte stack message, type 0x8A, built by
0x66ECD0) and 26 (`SendEnhanceReligion`, 0x512810, 200 bytes, type 0x8B, 0x5E7B00) store the player and religion at +0x30/+0x34, the beliefs and the holy city's coordinates at +0xB8
onward, THEN `memset` the name field `char[0x80]` at +0x38 and copy the name into it without a bound. So a religion name of 128 to 151 bytes (found; 128 to 143, enhance) overwrites the
message's own beliefs and coordinates (128 bytes: the low byte of belief 1 becomes 0), and a longer one reaches the return address as in 52.1. The popup's box (16 characters) cannot
send that much; a mod's script calling `Network.SendFoundReligion` or `Network.SendEnhanceReligion` can. The DLL then sees beliefs it did not choose (`CanFoundReligion` checks them) and a
name of 128 bytes or more, refused by the take on every machine (the pin fails fast on exactly 128). Not run.

**52.7 Games, saves and D24 [L, workstation, headless x64, VP 5.5.1, SLOT #52137 (START in `run.txt`), 2026-12-20 01:51-02:44 EST; `cmp.txt`, `d24-report.txt`].** Arms with the same
fast configuration (no LTO): pin `2c768b2a` (of `e90b3913f`), take `380f100d` (of `3ad63fadb`); server `55b750d0`. No AI path calls the changed code with a name (`CvUnit::DoFoundReligion`
passes NULL; no AI renames a league) [C], so games cannot differ; the plays confirm the builds: Standard fixed seed 0 -> 200 statistics IDENTICAL (386,888 rows), last save EQUAL but the
GUIDs of a new game; HUGE_0350 350 -> 400 statistics IDENTICAL (618,356 rows), last save body EQUAL. **Saves both ways** (D239): the huge games' turn-400 saves of pin and take, each loaded
by both DLLs: written again at once EQUAL, after 3 turns EQUAL (no saved field changes). **D24 of the take: PASS**, tiny, standard and huge, parts 1 to 3 (x64 fast `380f100d` against the
i0 release without LTO `529e5df6` of `323ee120d`, `run_d10.py --jobs 2 --d18-x86 yes --d18-x64 yes`, 02:05-02:43): direct plays x86 = x64 36,853, 386,888 and 618,356 rows (batch 5's
values, 51.6); its standard and huge x64 plays equal this ticket's take plays.

**52.8 Verdict and what is not verified.** Take the DLL half on both lines in the next pin batch, layer fixes, upstream's commit under its author (carry row text
`server/evidence/5855/carry-row.txt`): it removes the receiver's fail fast on a 128-byte league or religion name and changes no game and no save. It does NOT remove the crash players
meet (52.3): that needs a check before the EXE's copy, which VP64 does not ship today (routes and costs: `known-crash-causes.md` K88). Not verified: the per-build outcome on the
sender (EXE build 26577625 not read; the 128-byte low-byte case was read only for 4390913); a live rename in the EXE (my queue place was headless on oldpc: a headed job on a
game instance with a World Congress save would settle 52.1 and the outcome per DX version); a network game; a release build (LTO, PGO) and the 43-civ pair (the batch's gates); the
religion messages (52.6) live. If upstream merges or changes #13927 first, take that form and compare patch ids.
*Corrected 2026-12-20 (ticket 5860): VP64 now has that check, in the proxy (52.9); "VP64 does not ship today" above held until then.*

**52.9 The proxy cuts the name before the EXE's send (ticket 5860, 2026-12-20; K88 route 2).** `proxy/src/proxy_name_trim.cpp`, called at each `RegisterScriptLibraries` hook
(`ProxyUiBridgeRt::OnStateRegistered`). How the EXE gives its scripts `Network` [C, headless Ghidra read of build 4390913 by impl-5860; 26577625 not read for this]:
- The EXE has one Lua VM for the whole process. `Network` is ONE real table in the VM's main globals (`_LOADED._G.Network`), made with the first context and kept until the EXE ends. Every
  context, front end or in game, gets an empty table of its own named `Network` whose `__index` is that real table and whose `__newindex` raises "Attempt to modify read-only table". So one
  raw write into the real table reaches every context, those that exist already included, with and without EUI; a script cannot replace a function there, and a wrap in one context's own
  environment is not possible.
- The EXE makes `Network` before it asks the DLL for its globals, in every place that makes a context, and it asks before the first in-game context runs its file. So `Network` is there at
  every run of the hook. When a game ends the EXE forgets the DLL's globals and asks again for the next one (the same VM, the same `Network`).
- The three sends take the name as argument 3 (`lua_tolstring`, no length check), the other arguments are integers (`SendLeagueEditName` 3 arguments, `SendFoundReligion` 9,
  `SendEnhanceReligion` 7), and they return nothing.
- Callers [C, the Lua files of a VP 5.5.1 instance: BNW, CP, VP, the EUI compatibility files, EUI]: only `LeagueOverview.lua` and `ChooseReligionPopup.lua`, as `Network.X(...)` at the
  click. No file keeps one of the three in a local. EUI's `local Network = Network` (four files) holds the read-only table and reads through it at the call. VP's enhance popup passes nil as the name.

What the proxy does: a chunk of Lua, compiled once per VM, puts a Lua function in front of each of the three in the real table. A string argument 3 of more than 127 bytes is cut to at most
127 on a whole UTF-8 character (upstream's trim gives the same text; bytes that are no UTF-8 are cut at 127); every other call goes on with the same values and the same number of them, and
results and errors come back as they were. One small change: the EXE's own message for a wrong argument ("bad argument #1 to ...") no longer names the script's line. A record in the registry
keeps a second registration, or the next image of the proxy in the same process, from covering them twice. The functions are Lua and reach no C function of the proxy, because the VM outlives
the proxy's image (a mod change unloads it, `proxy-design.md` 38.3): a C closure left there would point into unmapped code. So after a switch back to the stock DLL in the same process the
trim stays: a name trim, no more. If other code puts its own function over one of the three in the real table, the next
registration covers that function again: one more layer per game left, harmless (a name cut already is not cut again). With the patch off from the start nothing of it exists (the hook runs only once the 64-bit server has answered).
Log: at the cut one line in Lua.log (once per process); at the next registration (the next game of the same process), or else at the proxy's
orderly shutdown (exit to Windows; `ProxyLua_InertImage` reads the record), one LOUD line in vpproxy.log with the function and both lengths. Neither holds the name.
Cost: a few table accesses per registration, nothing per frame, about 0.2 us per call of one of the three sends and 0.9 us when it cuts (unit test, workstation, clang-cl x86 [L]).
**Network games:** the cut is made on the sender's machine before the send, so every machine receives the same short name; it cannot make them differ. **Limits:** a long name that arrives from
another player's unpatched machine, or from a save, is not changed here (the receiving side is the DLL half, 52.2).
Tests: `proxy/tests/name_trim/test_name_trim.py` (stock Lua with the EXE's table shape, 91 checks; without the trim the 34 about long names fail; also under ASan). The release build of the proxy is OK (2026-12-20).
**Live [L] (ticket 5864, 2026-12-20, oldpc, VP 5.5.1 with EUI, DX11, EXE build 4390913, 0.1b9h2 with a proxy of its own tree plus the trim, `server/evidence/5864/`):** the World
Congress' rename box with 48 Korean characters (144 bytes, put in by Lua) and its own OK function: the game goes on; sent with the host's id the DLL gets 42 characters, 126 bytes; 200 letters
arrive as 127, a name of 127 bytes whole; a turn was played. One line in Lua.log (the EXE's `print` takes it there, under the calling context's name) and, at `UI.ExitGame`, one LOUD line
in vpproxy.log. The main menu alone makes no new registration: after `Events.ExitToMainMenu()` and a terminate there vpproxy.log has no LOUD line, only Lua.log has one; the next registration
comes with the next game. Not run: an arm without the trim, the rename by mouse and keyboard, the two religion sends in a game, EXE build 26577625, DX9, a network game.

## 53. #13933 (the World Congress vote cache filled only by the game core's update) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 5902, 2026-12-21)

Evidence and scripts: `server/evidence/5902/` (README there). Upstream VoxPopuliTeam/Vox-Populi #13933 by JohnsterID (trusted, D358), open, opened 2026-12-21 08:19 UTC, one
commit `fb771f805` (authored 2026-12-20 21:36:32 +1100, parent `1301e9ec5`), +8 -3 in `CvVotingClasses.cpp` (only `CvLeague::CalculateStartingVotesForMember`), read whole
2026-12-21: the three writes of the member's vote cache now run only `if (CvGame::IsGameCoreUpdate())`. Picks in an own clone (`C:/c5-64bit-work/5902/fork`: `git init`,
`fork_identity.py set` before any commit, shallow fetches of the pins from 5876's clone and of `refs/pull/13933/head` from GitHub; no alternate, nothing pushed), on the
present pins (deps/dll.lock x64-0.1b10f-pins `90095357a`, deps/i0.lock i0-0.1b10f-pins `09b8bcc35`, main `470bbdc61`): x64 `d4b04882c`, i0 `2c1f53f54`, author JohnsterID with
the noreply address. **Neither applies clean**: both pins' `CvVotingClasses.cpp` (the same blob `2e2791fe75` on both lines; upstream's parent `04d530c4bd`) key the cache on
`GC.getGame().GetCacheStamp()` (row `be9fa53c4`, bug 0116 fix 2, `x64-dll-port.md` 9.10), upstream on `getTurnSlice()`. One hand resolution, the same on both
(`resolve_5902.py`): the PR's comment and guard around the pins' three writes, key `GetCacheStamp()`; one paragraph added to the message says so. Result blob `8238be840c` on
both, patch id `a869e1e1` on both (upstream's `00c28098`; the diffs differ only in that token on the removed and the added line). The guard's `IsGameCoreUpdate()` with the
update thread is #13847 (row `265b985f0`), on both pins. The file has no `#line` line. Marks: `[C]` source read, `[L]` run.

**53.1 What the cache is and who reads it [C, `90095357a`; line numbers of that tree].** `CvLeague::CalculateStartingVotesForMember(player, bFakeUN, bForceUpdateSources)`
(`CvVotingClasses.cpp` 4046) returns the member's cached count when the member's key equals the game's key (4052), else computes the count and, when the league is not
in session (or `bForceUpdateSources`) and not `bFakeUN`, rewrites the member's `sVoteSources` text (4258, a SAVED field) and stores the count and the key (4374-4376;
the three cache fields are not saved). The game's own readers, all inside `CvGame::update()`: the diplomacy AI (approaches, competitors, league allies, victory block
levels, `GetDiplomaticVictoryProgress`), the grand strategy AI, the economic AI's diplomat strategy, the religion AI's belief scores, the league AI's vote scores and
desired vote commitments (`GetPotentialVotesForMember`), the espionage AI's diplomat cities (`GetDiplomatUsefulnessAtCiv`), and the league itself (`StartSession`,
`AssignStartingVotes` with `bForceUpdateSources`, `AssignProposalPrivileges`, `AssignNewHost`, `FinishSession`'s vote shares).

**53.2 The screens' calls, and which reach the cache [C, the Lua of `90095357a`'s tree: `(2) Vox Populi`, `(3a) VP - EUI Compatibility Files`, `UI_bc1`].** Every one runs
the DLL's Lua binding in the server (a `kRt_LuaCall` on the channel of the EXE thread that runs the script; the proxy keeps no answer of these: none of the names is in
`proxy/src` or `server/src`) and reaches the cache exactly as the 32-bit DLL in the EXE would:

| Screen (file) | Lua call | Reaches `CalculateStartingVotesForMember` |
|---|---|---|
| World Congress (`LeagueOverview.lua` 376, 380; every member, at each refresh) | `league:CalculateStartingVotesForMember(p)`, `league:GetMemberDetails(p, active)` | yes, directly; `GetMemberDetails` -> `GetMemberDelegationDetails` (6391) |
| World Congress, proposals and resolutions (258, 301, 319, 453-510, 1596-1600) | `league:GetResolutionDetails(...)` | yes: `GetResolutionVoteOpinionDetails` (5897, 5980: every member; 6011: the observer) |
| World Congress (187, 378) | `GetRemainingVotesForMember`, `GetSpentVotesForMember` | no (the member's `iVotes`, `iAbstainedVotes`) |
| Victory progress (`VictoryProgress.lua` 639) | `pLeague:CalculateStartingVotesForMember(active)` | yes |
| Trade screen (`TradeLogic.lua` 3879-3968, VP and EUI copies) | `pLeague:GetPotentialVotesForMember(a, b)`; `g_Deal:IsPossibleToTradeItem(..., TRADE_ITEM_VOTE_COMMITMENT, ...)`; `g_pThem:IsTradeItemValuedImpossible(TRADE_ITEM_VOTE_COMMITMENT, ...)` | yes: `GetPotentialVotesForMember` 3952; `CvDeal::IsPossibleToTradeItem` -> `CanCommitVote` (`CvDealClasses.cpp` 1105) -> `GetPotentialVotesForMember`; `GetTradeItemValue` -> `GetVoteCommitmentValue` (`CvDealAI.cpp` 996, 3220, 3366) |
| Trade screen (EXE interface) | `ICvDealAI1::DoHumanOfferDealToThisAI`, `DoEqualizeDealWithHuman` | yes, for a deal with a vote item (`GetDealValue` -> `GetTradeItemValue` -> `GetVoteCommitmentValue`; the AI's side `DoAddVoteCommitmentToThem/Us` -> `GetDesiredVoteCommitments`) |
| EUI's top panel, city banners, notification panel, tooltip library; VP's `DiploRelationships.lua` | `IsPossibleToTradeItem` for other items (resources, gold) | no (only `TRADE_ITEM_VOTE_COMMITMENT` reaches `CanCommitVote`) |

**53.3 Does our split make it worse? No; the pins already do better than upstream master, and the PR closes what is left [C].** Two windows exist:
- *A screen read between two updates* (upstream's case: its turn-slice key is the next update's, so that update used the stored count). The pins' key `GetCacheStamp()`
  changes at the start of every `CvGame::update()` (`CvGame.cpp` 1701) and with the turn slice (5163), so a count stored between two updates is never used by an
  update, on either line, with or without the PR (bug 0116's second cause, found 2026-11-13 through c5h's checkpoint Lua, `x64-dll-port.md` 9.10). What the PR
  changes there: the screen's read no longer stores, so later screen reads before the next update compute again instead of hitting.
- *A screen read during an update.* The EXE's UI thread keeps calling the DLL while the core thread is inside `Update` (engine contract 2); the server serves the ui
  channel on its own thread, concurrently, with the lock depth of the EXE thread's live wrappers, which can be 0 (`proxy-design.md`, the `Count` race of 2026-11-14).
  Such a read computes with the update's current key and stores; the update's later reads in the same slice then use the screen's count, also after the update's
  own changes. That is so in the stock EXE (its UI Lua read is just as unlocked) and in our split alike; the split changes only the timing of the window (each read
  crosses the IPC), not its existence. In a network game each machine's screens read at their own moments, so machines can play an update with different counts
  (multiplayer, epic 5393); in single player the AI's update depends on the open screen. **The PR closes it on both lines**: on the ui thread
  `CvGame::IsGameCoreUpdate()` is false, because `s_dwUpdateThread` holds the core thread's id and the server's `IsGameCoreThread` is `SrvRemote::InUpdate()`, a
  thread-local depth (`server/src/remote/srv_rt.cpp` 33, 629; the direct server's `t_bInUpdate`, `srv_ifaces.cpp` 384). Calls the EXE makes back into the DLL on its
  core thread during `Update` (Lua events the EXE runs there) cross on the core channel, inside the depth, and still store, as in the stock game.
- *The stamp row keeps its place beside the PR* (D429's re-earn rule, for when upstream merges #13933): D24's 32-bit host c5h answers `IsGameCoreThread` true always
  and runs its checkpoint Lua after every turn (`headless-host.md`), so under the PR's own key (`getTurnSlice`) those reads would again store a count for the next
  update: the 0116 difference between x86 and x64. With both, a count is stored only by a game-core call and used only within its own stamp.
- *What the PR leaves*: a screen read still rewrites the member's saved `sVoteSources` text when it computes (4258). The text is a function of the state at that moment
  and every update that computes rewrites it, but a save made between updates can hold the text of a screen's moment. Not changed by the PR; no game difference.
- The multithreaded AI line (x64-0.1b10f-mtai-pins, 5876's `fdab511`): its parallel work (trade path searches, city distance maps) does not reach the vote functions
  (none of its changed files is `CvVotingClasses.cpp`, `CvDiplomacyAI.cpp` or `CvDealAI.cpp`), so its helper threads (where `IsGameCoreUpdate()` is false) do not
  change what the PR does [C, file list; not run].

**53.4 The screens' reads, called in the server [L, workstation, headless x64 fast, VP 5.5.1, SLOT #54114 (START #54126), 2026-12-21 04:34 EST; `probe-out.txt`].**
`probe_5902.py` puts the same scratch hook into a tree of the pin and of the pick (never carried): `Game.Test5902` reads a member's cache key and counts, bumps the
game's stamp as the start of an update does, changes a member's extra votes, and makes one read as the game core's own (with `s_dwUpdateThread` set to the caller's
thread, so `IsGameCoreUpdate()` is true, as inside `CvGame::update()`). `probe_5902.lua` ran once after loading HUGE_0350 (turn 350, World Congress not in session,
28 members: 7 voting majors 0-4, 6, 7 and 21 city-states, whose count is 0 and is neither computed nor stored: `CanEverVote` is false), outside any update as a screen
is; there `IsGameCoreUpdate()` read false on both arms. Builds: pin hook `64a48587` (on `90095357a`), pick hook `71c4492d` (on `d4b04882c`); server `55b750d0`.

| | Pin | Pick |
|---|---|---|
| Screen reads that stored a count (each after a stamp bump; `CalculateStartingVotesForMember` as the Congress and victory screens, `GetMemberDetails` as the Congress screen, `GetPotentialVotesForMember(active, p)` as the trade screen; 28 members each) | **21 of 84** (7 of 28 each: every voting member) | **0 of 84** |
| A screen read, the member's extra votes + 3, then the game core's read **in the same stamp** (a screen read during an update) | **stale on all 7** (the core read the screen's count, e.g. member 1: 14, not 17) | **fresh on all 7** (17) |
| The same with a stamp bump before the core's read (a screen read between two updates) | fresh on all 7 | fresh on all 7 |

So 53.3 holds as read: the pin's stamp already keeps a screen's count out of the next update, the window left is a read in the update's own stamp, and the pick
closes it. Every change was put back (extra votes, a last bump); the arms then played turn 351 (`result: passed`, 7.5 s each). JohnsterID's numbers (588, 10 and
126 storing reads -> 0) are of upstream master with the turn-slice key; the pin's 21 -> 0 here is the same effect measured by stamp.

**53.5 AI games, saves and D24 [L, workstation, headless x64, VP 5.5.1, SLOT #54114 (START #54126, END #54128), 2026-12-21 04:34-04:42 EST; `cmp.txt`, `d24-report.txt`].**
Arms with the same fast configuration (no LTO, `build.py --unlocked --config fast --shorten --stubs keep/pins-5.5/deps-x64-release/stubs`): pin = 5876's fast build of
`90095357a` (`a4b61094`), new = `d4b04882c` (`45a395a1`, GAP #54113, START #54115, 04:22-04:24); server `55b750d0`. A headless game has no screen. (Corrected
2026-12-23, ticket 5998 [L]; was: "so the guard is true for every call that stores [C]". It is not: when run_server.py hands player 0 to the computer after a load, `Game.SetAIAutoPlay`
from Lua calls `CvGame::setAIAutoPlay`, which chooses production in that player's cities outside `CvGame::update`, and `GetDiplomaticVictoryProgress` asks for the votes there: 27 times from
HUGE_0350, 10 from its T357 save, 0 in Standard T206. Without the PR the first is stored and the other 26 or 9 are answered from it, before the next update's new stamp; with it each is
computed anew. Never read inside an update, statistics IDENTICAL either way. Read only, not measured [I]: nothing that decides votes changes between those calls, so the stored and the fresh count are the same: `server/evidence/5998/who-games.txt`, `who.txt`.) The plays confirm the builds: Standard fixed seed 0 -> 200 statistics IDENTICAL (383,859 rows; 141 s each), last save body EQUAL
(22,145,022 bytes, 0 differ beside the two GUIDs of a new game); HUGE_0350 350 -> 400 statistics IDENTICAL (618,252 rows; 237 and 240 s), last save body EQUAL
(37,660,838 bytes, 0 differ). No saved field changes (the cache fields are not saved; `sVoteSources` is written as before), so saves load both ways; not run again.
**D24 tiny: PASS** (`run_d10.py --games tiny --allow-subset --jobs 2 --d18-x86 yes --d18-x64 yes`, x64 `45a395a1` against the i0 pick's release build without LTO
`1f98845c` of `2c1f53f54`, 92 s): parts 1 to 3 pass, the only exception used `dll-version-string`; direct plays x86 = x64 36,853 rows (batch 5's value, 51.11).

**53.6 Verdict for the next pin batch.** Take it on both lines, layer fix (D429), upstream's commit under its author with the one hand resolution of 53 (the pins'
key kept); carry row text `server/evidence/5902/carry-row.txt` (needs `be9fa53c4` and `265b985f0`). It removes the last way a screen's read decides the World
Congress counts an update uses (a read during the update: in the server the ui channel runs beside the core thread), which matters for network games (epic 5393) and
for single player with the Congress screen open; it changes no AI game and no save. Row `be9fa53c4` (the stamp) stays: 53.3. Bundles and patches:
`C:/c5-64bit-work/5902/bundles/` (README of the evidence).

**53.7 Not verified.** A release build (LTO, PGO) and the 43-civ pair (the batch's gates); the live game with the EXE and the Congress screen open during an AI turn
(the probe calls the functions as the screens do and emulates the core's read; a real UI-thread read inside `Update` was not timed); a network game (JohnsterID
reports LAN games of 4 and 8 players identical); the multithreaded AI line (53.3, read only). If upstream merges or changes #13933 first, take that form, keep the
pins' key and compare the diff.

## 54. #13852 (the path finder's stale movement checks) and #13857 (tactical scores and distances reused), read against both VP 5.5.1 pins: the fixes are in already, the rest is small (ticket 5558, 2026-12-23)

CIVITAS-John (trusted list D358). #13852 `562cfa90522f` (merged upstream 2026-12-22 as `1978ac93e`), #13857 `73f38c890` + `eafd9bb46`
(merged as `23ad052fa`). Read 2026-12-23 against the x64 pin `90095357a` and the i0 pin `09b8bcc35`. **Nothing built, run or timed.**
**What each statement rests on.** READ `[C]`: what the two PRs change, what our pins hold, whether a game result can change, the meetings and
both traps (source of both pins and trial merges; no trap was seen in a run). MEASURED EARLIER `[L]`, on another base: every share in % of a
turn below is from the sampled profiles of `bc9f5dde3` (G = VP55-HUGE_0350-B, L = HI-0771-LC21B55-T200;
`perf/evidence/0562/shares-bc9f5dde3-a.txt`), before P3, P5, P6, P14 and TARGETS were in, not of today's pin. ESTIMATED `[I]`: the gain left,
derived from those shares.

**54.1 #13852, part by part [C, both pins' `CvAStar.cpp`, `CvAStarNode.h`].**

| Upstream's part | Can it change a game? | On our pins |
|---|---|---|
| Old tags cleared when the 16-bit search counter wraps | yes: a node could pass as current with another unit's answer | have it: A10 `0b2987a45` (32-bit counter), both pins |
| `CommonNeighborIsPassable` fills the tile between | yes: an old or empty answer | have it: `d4ede3663` (4813), both pins, the same call |
| `PathValid` fills each candidate (airlift targets found only after a stop) | yes, for extra children; not for neighbours, which were filled before | have it: `d4ede3663` refreshes the extra children in `CreateChildren`, both pins |
| Neighbours no longer filled when a tile enters the queue | no, time only | x64: P14 `dd6e432f0` (PF5). i0: not there |
| No expansion of a tile without moves and turns, unless it has transport | no, time only | x64: P14 (PF7), but its extra-children call still runs. i0: not there |
| `UnitPathGetExtraChildren` returns at once without transport (`hasTransport`) | no, time only | neither pin; 0.16 / 0.11 % of a turn, inclusive, for the whole function (G / L, `bc9f5dde3`, `perf/evidence/0562/shares-bc9f5dde3-a.txt`) |
| `ScoreCombatUnitTurnEnd` reads the plot's stored visibility flag | no: set once from the same call for the same player, the board does not change during a search | neither pin; inside the 0.79 / 1.16 % of `ScorePlotForMove` |

So on our pins #13852 changes no game result: its three corrections are ours since DLL batches 4 and 5.

**54.2 #13857, part by part [C].** All parts keep the result: the values are read from the real board, which a search does not change,
and the reused danger has the same unit, plot, self damage and position as the second look-up. Distances in a table by plot: x64 has them
(P3's TA2 `70392d111`, filled by `VP64_SPEED_TARGETS` `90095357a`), i0 not. Left for x64: the start score once per unit, the second
danger look-up, and the citadel, camp, improvement and city-distance reads per scored tile. They sit inside `ScorePlotForMove`
(0.79 / 1.16 % of a turn) and `canProbablyEndTurnAfterAssignment` (0.17 / 0.28 %) (same shares file, an older base than the pin).
**Estimate from `bc9f5dde3`'s shares, not measured: at most about 0.3 % (G) and 0.5 % (L) of a turn [I].** Upstream's 12.6 % is of tactical search time, not of a turn, and
includes the distance table we have. It also adds work per plot of every search and makes `CvTacticalPlot` larger.

**54.3 Meetings with carried changes (D429) [C, trial merges with `git merge-tree`, no checkout].**

| Carried | With | What must happen at the rebuild that has both PRs in its base |
|---|---|---|
| A10 `0b2987a45` | #13852, conflict (both pins) | redundant for correctness; keep one form |
| `d4ede3663` | #13852, conflict (both pins) | superseded; drop it if #13852's form stays |
| P14 `dd6e432f0` | #13852, conflict (x64) | superseded in idea; its guard is not: see the first trap |
| P6 `ac643a33` | #13852, no conflict shown | **trap 1** |
| P5 `b5e4cfc09` | #13852, no conflict shown | PF4 reads `bEndTurnDangerKnown` after `PathValid`: right as it is |
| P3 `70392d111`, TARGETS `90095357a` | #13857, **merges without a conflict and is wrong** | **trap 2** |

- **Trap 1.** P6's PF6 in `CreateChildren` reads a child's cache BEFORE `PathValid`. P14 fills it first, but only where its guard allows;
  in the other searches (air units, the lift events) the fill in `NodeAddedToPath` is what makes PF6 right, and P6 does not exclude air
  units. Taking upstream's deletion of that fill there makes PF6 skip children on an earlier search's answer, the very fault #13852 mends.
  The child must be filled before PF6 in every unit search.
- **Trap 2.** #13857 turns `gDistanceToTargetPlots` from a map by domain into a vector by plot. P3 calls `.find(DOMAIN_LAND)->second` on it
  (does not compile), and TARGETS writes `gDistanceToTargetPlots[DOMAIN_LAND];` only to make it non-empty: on an empty vector that is an
  access out of range, and the vector stays empty, so `GetPlotDistanceToTarget` would answer straight-line distances. For x64 the distance
  part of #13857 is left out, or P3's TA2 and TARGETS are rewritten onto the vector.

**54.4 Decision (MC-B, 2026-12-23): neither is taken now.** No take of #13852 on either pin, and none of #13857 on its own: no game is wrong without them, and the gain left
is at or under what a series can show (P14's grade A, 12 runs an arm: smallest detectable 0.47 % on G; its L interval +-0.4 %). Both come
with the next upstream release; 54.3 is the work list for that rebuild. Nothing for 5.4.8 (no crash or desync shown, D410).
**Not verified:** the shares on today's pin, trap 1 in a run, and the gain itself.

## 55. #13919 (plot yields read only inside the work range) and #13922 (a city-capture forecast that counts earlier damage) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 6010, 2026-12-23)

**LOCAL commits**, on DLL batch 7's tips (x64 `197833007`, i0 `48b98568`) + 5875's commit, in 6009's own clone; nothing is on the fork. All four picks are clean and keep upstream's patch ids.

| Upstream | Author | Merged as | x64 | i0 | Patch id |
|---|---|---|---|---|---|
| #13922 | CIVITAS-John | `bfe415ee7` (merge `70d3041b`), 2026-12-22 | `58ab63a9` | `e709e60c` | `aa346980` |
| #13919 | JohnsterID | `de008902f`, 2026-12-22 | `daa5e59f` | `4eee87ad` | `18ff6a0d` |

No carried change of ours touches these lines, no `#line` number changes, no saved field.

**55.1 #13919 [C].** `CvBuilderTaskingAI::ScorePlotBuildBase` read the plot's current and projected yields for every plot, though they are filled only for a plot inside its cities' work
range; outside, the read gave the plot before's values, or unset ones in the first scoring after a load. Every use sits inside the `bIsWithinWorkRange` block, where the read now is: **no change of play**.

**55.2 #13922 changes the AI's BEHAVIOUR [C].** `CvUnit::getMeleeCombatDamageCity`: when the attacker would die and the city would fall, the unit wins and its loss is capped. The cap was hit points - 1, also when
the tactical search had already planned damage for this unit earlier in the same turn (`iExtraSelfDamage`); now it is hit points - earlier damage - 1, as the unit-against-unit twin has it.
Who asks with earlier damage: only `ScoreAttackDamage` in the tactical search (through `GetSimulatedDamageFromAttackOnCity`). Real combat, Lua and the barbarians pass 0; `CvDangerPlots` passes one but does
not use the attacker's loss. With the old cap the search saw a unit left with less than 3 hit points and dropped the attack as suicide (`bSuicideCancel`), unless its aggression level was `AL_BRAVEHEART`:
a capture by a unit that had fought earlier in the same planned turn was thus hardly ever planned. Now it can be.

**55.3 Shown 2026-12-23 [L, headless, x64 fast builds, i0 release without LTO, VP 5.5.1 data; START #57309, results `server/evidence/6010/`, tools `server/evidence/6009/`].**

| Check | Result |
|---|---|
| A/A twin of the base (Standard to T200, HUGE_0350 to T400) | identical statistics and save bodies |
| #13919 alone against the base, both games | **identical**: 383,859 and 618,252 rows, save bodies equal byte for byte but a new game's two GUIDs |
| reads that #13919 takes away | 12,612 of 4.87 million (Standard), 376,500 of 7.69 million (HUGE) were outside the work range: the line is reached, the value never used |
| #13922 forced on HUGE_0350 (12 melee units, a falling city, all but 43 hit points already planned away) | forecast 42 in all 12, with the old cap hit points - 1 (99 to 139); without earlier damage unchanged |
| #13922 in the games themselves | its case **did not occur**: about 73,000 forecasts against a city (35,066 Standard, about 38,000 HUGE without the forced probe's own calls), 19 of them capped, none with earlier damage; so both games are identical with and without it |
| D24 tiny, x64 against i0, both picks | pass |

Those are one Standard game and 50 turns of one Huge game, no wider sample: the case is rare there, not impossible. **Not shown:** a real game in which the AI takes a city because of #13922. The 12 lines in
`cases-huge.txt` are the forced ones (T350), not finds in the game.

DLLs: base `ed99a21f`, #13919 alone `fe2a1b7e`, both picks x64 `6ea0c8ca` and i0 `258dd80a`, probe `e4e86de2`. The probe (all three takes of 6009 and 6010 with counters) with the old cap plays #13886's game
exactly, so its counters changed nothing. No speed was measured: none is claimed.

## 56. #13903 (computer players check their ideology again) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 6018, 2026-12-23)

**LOCAL commits** on 6010's tips (55), in the own clone `C:/c5-64bit-work/6018/fork`; nothing is on the fork or upstream. Upstream #13903 is OPEN, head `db875d5376` (Hokath, 2026-12-18, one commit, +3 -5).

| Line | Commit | |
|---|---|---|
| x64 | `583fed7f` | the pick, clean, author kept, patch id `774df8d5` = upstream's |
| x64 | `326e4a60` | ours: one `#line` number in CvPlayer.cpp (43150 to 43148) |
| i0 | `bc54fe41` | the pick, clean, same patch id |

**56.1 What it changes [C].** `CvPlayer::doTurnPostDiplomacy` called `DoMasterIdeology()` for humans only; now it runs for every player. It leads to `CvPolicyAI::DoConsiderIdeologySwitch`.
Not new behaviour: up to Release-5.4.5 computer players reached that function through `CvPlayerPolicies::DoPolicyAI` (`CvPolicyClasses.cpp:6217-6222` there), and its text is the same as the pin's (diff empty, 269 lines). #13289
took them out (5.4.6 to 5.5.1; upstream issue #13699). One difference to 5.4.5: the check now comes after `AI_ChoosePolicy()`, so a computer player picks the tenets it gets back only on its next turn.

- **A vassal** whose master has another ideology switches at once, with no waiting time. This holds for a computer player under a HUMAN master too: it takes the human's ideology (as the PR designs it; MC's ruling #57518: accepted, the player note says it).
- **Public pressure**, computer players only: a preferred other ideology, public opinion unhappiness, and happiness under 20 of 100 that the switch would lift to 20 (or under 35 with a running revolt counter), at most once in 30 turns.
  A human returns before this part, as before.
- **The cost is the same for every switch, whoever makes it and why** (`CvPolicyClasses.cpp:5617-5626`, `CvPolicyAI.cpp:651`; the human's own button too, `CvDllNetMessageHandler.cpp:708`): 3 turns of anarchy, the old tenets minus 5 given back as free ones
  (never under 0; VP's value), stored culture 0, buildings of the old ideology lost. The free tenets seen where that formula gives none are, as read, the early adopter's bonus.
- No saved field changes. No random draw was found in the function, in `DoSwitchIdeologies` or in `SetPolicyBranchUnlocked` (word search), and it is called in turn processing only.

**56.2 Shown 2026-12-23 [L, headless, x64 fast builds, i0 release without LTO, VP 5.5.1 data; START #57522; `server/evidence/6018/`]. Base = 6010's tips.**

| Check | Result |
|---|---|
| A/A: the base with this ticket's reading Lua against 6010's run (HUGE_0350 to T400) | identical statistics, equal save body |
| an AI vassal with another ideology (`S5674LATE`, T400, player 3 under 1) | base: keeps Freedom for 8 turns; take: Autocracy on the first turn, 3 turns of anarchy, tenets 3 to 0 and 1 free |
| an AI vassal of a human (forced) | base keeps, take follows the human |
| a human vassal of an AI (forced) | base and take alike: it is switched, as before |
| a human under pressure and very unhappy (forced, five strengths), and the same player as a computer player | the human keeps its ideology in all; the computer player switches in 2 of 5 with the take, in none with the base |
| saves both ways with the released DLL (0.1b9h3's, `3a027f87`) and with the base, the take's made while the vassal was in anarchy | all load and play three turns; a save written again at once by base and take is equal byte for byte |
| D24 tiny, standard, and huge T400 to 404 (holds the vassal's switch), x64 against i0 | pass |

**56.3 How many switch.** The base: none, in any game. The take:

| Game | Switches |
|---|---|
| the first two turns after the update, saves at T400, T350, T300 | 1 of 6, 0 of 6, 0 of 4 computer players with an ideology |
| Huge, T350 to 400 | 1: T382, a new vassal |
| Huge, T400 to 450 (the same game later) | 2: T400 (above), T427, a new vassal |
| another map, 12 major civilizations, T300 to 350 | 0; statistics identical with and without the take |
| Standard, new game | 1: T316, a new vassal. The game then ran another course: over at T363 with another winner and victory type, against T332 without the take |

All four were vassals following their master, in the turn they became one or the first after the update; **no switch by public pressure came up in these games**, only when forced. Four games are samples, not a rate.

**56.4 A flip-flop exists in the code and was forced once.** A vassal under strong pressure can leave its master's ideology, and the next turn its master pulls it back: T401 Autocracy to Order, T402 back, then nothing more to T440. It cost that player
4 of 40 turns in anarchy and its tenets went from 5 to 0; it had 3 again at T439. The 30-turn wait limits the pressure half, so by reading it can come again after about 31 turns at the earliest. In the four games no player switched twice. A vassal also
follows when its master switches: with player 1 forced to Order, its vassal 3 went along in the same turn, one turn after its first switch. By reading only: a vassal of a TEAM whose members have different ideologies would be switched every turn (team games).
Same code as 5.4.5; no mend was made.

**56.5 Player note (text).** "AI civilizations react to ideology again, as they did up to Vox Populi 5.4.5. An AI vassal takes over its master's ideology at once, also when you are the master, and a very unhappy AI may change its ideology under public pressure. It costs
them 3 turns of anarchy, up to 5 tenets and their stored culture. In a game you already have, an AI vassal with another ideology than its master changes in the first turn after the update. Your own ideology is not touched by this change."

**Not shown:** multiplayer; a pressure switch in a free game; team games; vassals of a human over many turns; whether the AI plays better. No speed was measured: none is claimed.
DLLs: take x64 `7f2c9786`, i0 `36d9e6ec`; base x64 `6ea0c8ca`.

**Tools for the next take:** `server/evidence/6018/take.sh <ticket> <step>` with a `conf.sh`, reading Lua and judge of the ticket's own. Trap: the first version put the base's DLL into its arm under another name, the rehearsal with stand-ins passed, and 17 runs were void;
the script and the stand-ins now check for the DLL.

## 57. #13886 (a worker's path search waits until a job needs its travel time) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 6009, 2026-12-23)

Upstream #13886 (CIVITAS-John, merged 2026-12-22 as `2a7dd59b5`, patch id `f823d7e0`; `CvHomelandAI.cpp/.h`, +62 -22).
**LOCAL commits**, on DLL batch 7's tips (x64 `197833007`, i0 `48b98568`) + 5875's commit, in 6009's own clone; nothing is on the fork.

| Line | Commit | |
|---|---|---|
| x64 | `6df55190`, then ours `2ee4707f` | one hand resolution (P7, 57.2); ours changes `#line` numbers only (6 numbers, `line_check_0986.py --fix`) |
| i0 | `e17dc512` | clean, upstream's patch id |

**57.1 What it does [C].** `ExecuteWorkerMoves` made one path search (`CvPathFinder::GetPlotsInReach`, up to the workers' search range) for every worker at its start. Now a
cache local to the call (`WorkerReachabilityCache`, unit id -> start plot, moves, embarked, plots) is filled at the first `GetBuilderNumTurnsAway` that needs a travel time; an entry is
made anew when the worker has moved, has other moves left or has embarked since. A job on the worker's own plot needs no search. Nothing of it is saved.
**Play can differ [C]:** the search now sees what the workers handled before it did (they moved, built, freed or filled a plot), and the lazy rebuild of the danger map it may trigger comes later.
So this is not a pure speed change, and D24 or an identity check against the pin says nothing about right or wrong; 32-bit and 64-bit builds must still agree with each other.

**57.2 Conflict: only P7 (`VP64_SPEED_P7`, 5324), x64 only [C].** Both call sites of the directive weighting, and the signature of P7's twin (`P7TurnsAwayFn`, `P7GetWeightedDirectives`): they take the
cache where they took the map of all searches. P7's order stays right: HL3 asks for the travel time after the same filters and for the same pairs in the same sequence as the plain
function, so both forms fill the cache alike; P7's VERIFY build shares the cache and stays valid. Resolver: `server/evidence/6009/resolve_6009.py`. **At a layered rebuild (D429)** with #13886
in the base, P7's row needs this adaptation; it does not apply cleanly.

**57.3 Headless, 2026-12-23 [L; START #57309, `server/evidence/6009/`; rule pushed before any build].** Base = batch 7's tip + 5875's commit; fast builds `ed99a21f` (base), `18a773c6` (#13886).

- **Searches.** Standard to T200: 9,110 (one a worker and call) -> 5,688 (62.4 %). HUGE_0350, T350 to T400: 6,564 -> 5,147 (78.4 %). No worker needed a second search in a call. 5,156 and 4,568 travel times
  needed none because the job was on the worker's own plot.
- **Same game or not.** Identical in 4 of 6 games: Standard seeds 1001/2002, 1002/2003 and 1004/2005, and L 200 to 210. Different from T134 on (seeds 1003/2004) and from T383 on (HUGE_0350).
  The A/A twin was identical in the two games it was played in. **Both timing windows (G 351 to 358, L 201 to 210) are the same game in both arms.**
- **Play quality, reported, not judged.** In the four identical games nothing can differ. HUGE_0350 at T399: all numbers equal. Seeds 1003/2004 at T199, base -> #13886: population 751 -> 752, improved plots 477 -> 466, routes
  223 -> 251, pillaged 33 -> 27, idle worker turns 15.1 -> 16.6 %. The base's four seeds span 477 to 581, 167 to 241 and 15.1 to 16.0 % there. One differing game cannot say better or worse.
- **D24 tiny**, x64 against i0 with #13886 on both: pass.

**57.4 Turn time: no loss, no speed claim [L; oldpc, 2026-12-23, TB_GRANT #57499].** release-pgo, each arm trained by the release's recipe on its own source (base `4ec849dc`, #13886 `e81c00e9`; 0 functions without
a matching profile in either), headless, 12 interleaved rounds an arm, job `20261223-132642-b062`. Fixed beforehand (`RULE.md`): a gain counts from 0.5 % on, and only if the sampled path searches explain it.

| Game | base, s a turn | #13886 | difference | 95 % interval | path searches of the worker moves, share of the turn (3 sampled runs an arm) |
|---|---|---|---|---|---|
| G, VP55-HUGE_0350-B 351 to 358 | 2.6032 | 2.5996 | -0.14 % | -0.30 to +0.02 | 1.91 -> 1.48 % (change -0.44 +- 0.51 of the base's cycles) |
| L, HI-0771-LC21B55-T200 201 to 210 | 1.5087 | 1.5046 | -0.27 % | -0.36 to -0.18 | 1.35 -> 0.57 % (change -0.79 +- 0.45) |

- **No text may say that #13886 makes turns faster.** L's interval lies below zero, but the change is under the 0.5 % limit, and two separate trainings can move the code layout by that much; the sampled change is three
  times the measured one, so it does not explain it either. The intervals still allow at most 0.30 % (G) and 0.36 % (L).
- Fewer searches (57.3) save little time because the searches are small: all of them together were 1.9 % (G) and 1.4 % (L) of the turn. The take rests on its behaviour and on upstream's merge.
- L's statistics first differ in the rows of turn 211, after the timed window; G's not at all.
- **Disturbance.** Another worker's ssh reached oldpc at 13:50 to 13:53. By time stamps and a rule pushed before any number was seen, no timed round was hit (the last ended by 13:48:05); the 12 sampled runs were, and were played again (job `20261223-142127-c0e0`).
- **A trap for any A/B of a DLL change with a profile made before it:** linked with batch 7's profile the take had 16 functions without a matching profile, the base 3; the changed code would have been timed untrained.
  Train each arm on its own source, and count both (`server/evidence/6009/pgocheck_6009.py`).

**Not shown:** more than one differing game for play quality, a live client, multiplayer, 43 civilisations. **For the batch:** `server/evidence/6009/carry-rows.txt` (two x64 rows; the i0 pick is clean).

## 58. #13931, #13936, #13912, #13937, #13938, #13921 (six bookkeeping fixes) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 6019, 2026-12-23)

**LOCAL commits** on 6018's tips (56), in the own clone `C:/c5-64bit-work/6019/fork`; nothing is on the fork or upstream. All six are OPEN upstream, one commit each by JohnsterID; heads unchanged between 6011's review and the pick. All twelve picks are clean and keep upstream's patch ids.

| Upstream | Head | x64 | i0 | What a player sees |
|---|---|---|---|---|
| #13931 | `0ef1d09760` | `454ad506` | `d7056019` | no false "An error in the code has occurred" box in a World Congress with fewer major civilizations than proposal rights |
| #13936 | `04431aae34` | `d26356da` | `f1ceb934` | the unit after a missionary that wears out no longer skips its attrition |
| #13912 | `7af9e1f5c9` | `357472d7` | `13bce0f2` | the interim capital loses the Food from Villas when the real capital is retaken |
| #13937 | `17777f6eb8` | `20d6b255` | `7dbf2fdc` | cities gained after losing the Slater Mill, Smithsonian or West Point no longer get its bonus |
| #13938 | `fd9a77363f` | `af82a626` | `df710afd` | the interim capital loses the free policy buildings when the real capital is retaken |
| #13921 | `26081220c7` | `15ec4463` | `9de8fa7e` | Venice waits 2 turns between civilian purchases in a city with the Piazza San Marco, not 0 |
| ours | | `91ba0fb2` | none | one `#line` number in CvPlayer.cpp (43148 to 43157, for #13936's nine lines) |

**58.1 Read [C].** No `Serialize`, no saved field. A wrong value that a save already holds (doubled Food, a lost Mill's 20 %, a second set of free buildings) stays; none of the six repairs it at the load (a second set of free buildings goes when the capital moves again). No synchronous random number: attrition draws from
`CvSeeder`, a hash of the plot, and a unit that was skipped now makes its own such draw. #13931 changes one local counter: the same members propose as before.

**58.2 Shown 2026-12-23 [L, headless, x64 fast builds, i0 release without LTO, VP 5.5.1 data; START #57709; `server/evidence/6019/`]. Base = 6018's tips.** Each case is a new small game in which Lua sets up the event; none is a find in a free game.

| Case | Base | Take |
|---|---|---|
| #13938: capital with the six Tradition buildings taken and taken back: free buildings left in the interim capital | 6 | 0 (the retaken capital has 6 on both) |
| #13912: the same game with 4 Villas: Food from buildings left there | 21 (5 of the six buildings, 16 of the Villas, counted twice) | 0 |
| #13937: the Slater Mill's city lost, then a city founded: share of its Gold turned into Production | 20 % | 0 % (10 % in every city while the Mill stands, on both) |
| #13921: Venice with the Piazza San Marco buys a Worker whenever it may, 10 turns | 10 bought, the tooltip said "2 more turns" each time | 5 bought, every second turn, the tooltip's number is right |
| #13936: six Missionaries that all wear out on one turn | 3 left, every second one | 0 left |
| #13931: Duel game to T100, the game founds the World Congress itself | `iPrivileges == 0` in CvAssert.log | not there; the rest of that log, the statistics (15,167 rows) and the save are identical |
| saves both ways with the released DLL (0.1b9h3's, `3a027f87`) and with the base, HUGE T352 | | all load and play three turns; a save written again at once by base and take is equal byte for byte |
| D24 tiny, standard and huge, x64 against i0 | | pass |

**58.3 In free games nothing moved.** Standard 0 to 200 (383,859 rows) and HUGE_0350 to T400 (617,599 rows) have identical statistics with and without the eight picks of 58 and 59, and the take logs no failed check that the base does not.
So none of the six events had an effect there, although civilizations did lose their capital in both games: in these two games the fixes cost nothing and changed nothing. Two games are samples: a longer or other game can part.

**58.4 Player notes (text).** "Venice now waits 2 turns between two purchases of civilian units in a city with the Piazza San Marco, as the tooltip always said; until now it could buy one every turn." "When you lose your capital and take it back, the city that stood in
for it no longer keeps a second set of the free Tradition buildings and Rome's extra Food." "No false error message any more when a World Congress has only two major civilizations left."

**Not shown:** multiplayer; the Smithsonian and West Point (the same line of code as the Slater Mill); the error box itself (the server writes the check to CvAssert.log instead of showing a box); sessions after the founding (the DLL logs a check once per session). No speed was measured: none is claimed.
DLLs: take with 59's two picks x64 `8889baa8`, i0 `5d052a52`; base x64 `7f2c9786`. The take was built and played with 59's picks in it.

**Tools.** `server/evidence/6019/run_6019.sh case <case> <arm>`: each forced case is one 7 to 18 s game and needs no save. Trap: `.git/info/exclude` is shared by all worktrees; a line added there for one worktree hid 6018's evidence files from its own `git status`.

## 59. #13902 and #13910 (tooltips) for both VP 5.5.1 pin lines, DLL part only, waiting for the next pin batch (ticket 6021, 2026-12-23)

**LOCAL commits** in the same clone, for now on 58's tips; in the batch they come after 6020's. Both are OPEN upstream, by JohnsterID, heads unchanged since 6011's review.

| Upstream | Head | x64 | i0 | |
|---|---|---|---|---|
| #13902 | `bd675feb65` | `49d45e52` | `921a065a` | clean, patch id `f6957196` = upstream's |
| #13910 | `595506444c` | `ba7666e2` | `3e7739a1` | only `CvLuaCity.cpp`; the XML part deletes the row `TXT_KEY_NO_ACTION_NO_SUPPLY_PURCHASE`, which the DLL no longer reads |
| ours | | `8891af2e` | none | four `#line` numbers in CvCity.cpp (+2) |

**59.1 Read [C].** Texts only: no saved field, no random number. #13902 also mends the two validity checks that looked up a choice's required tech where its obsolete tech was meant; no row of `CityEventChoices` in the 5.5.1 database has an obsolete tech, so this matters to other mods only.

**59.2 Shown [L, the same place and builds as 58; `server/evidence/6021/`].**

| Case (forced, new Tiny game) | Base | Take |
|---|---|---|
| #13902: Leaflets needs Printing Press; the spy's owner has it, the city's owner has not (12 pairs): the text asks for it | 12 of 12 | 0 of 12 |
| the other way round | 0 of 12 | 12 of 12 |
| #13910: the human far over the supply cap: a Worker that may be bought | "Cannot Purchase this unit, as you are at your maximum Supply cap!" | no text |
| the same, a Warrior | two supply reasons | one, "Cannot Train this unit ..." |
| a Swordsman without iron, bought with Faith | no reason | "1 Iron needed to build this unit." |

What may be bought is the same on both. D24 tiny (and standard and huge): pass, in 58's run.

**59.3 Player note (text).** "Tooltips: a disabled spy mission now names what your own civilization lacks, not the city's owner; civilian units no longer show the supply cap as a reason, and units bought with Faith show missing resources."
**Not shown:** the screens themselves in the live game: the cases read the text the interface asks the DLL for.

## 60. #13923 (a sea shared by a city and its capital), #13924 (the closest free Great Work slot), #13920 (tiles freed when a blockading unit dies) and #13939 (tiles in sight at range 4 and 5) for both VP 5.5.1 pin lines, waiting for the next pin batch (ticket 6020, 2026-12-23)

**STATE 2026-12-24: TAKEN by the MC's decision (60.11), for the next pin change; batch 8 and beta 10 go without them.** On top of 6019's and 6021's picks (x64 `8891af2e`, i0 `3e7739a1`): x64 `10518849`, i0 `cdad5daf`. LOCAL picks in 6020's own clone, one commit each under JohnsterID's name, patch ids equal upstream's (`58cdb3f3`, `b166cba3`, `442f57e6`, `b2b508bf`) on both lines; on
x64 one commit of ours sets the `#line` numbers of `CvAStar.cpp`, `CvPlot.cpp` and `CvUnit.cpp`. Heads unchanged since [6011's review](upstream-open-pr-review.md). All four are open on upstream. The five changed
files compile on both lines (syntax only). Evidence and tools: `server/evidence/6020/`.

**60.1 What each does [C, read in the pick].** None changes a saved layout, draws a random number or touches a function of #13912, #13921, #13931, #13936, #13937 or #13938.

| PR | The fault | What a player sees |
|---|---|---|
| #13923 | `std::set_intersection` was given two lists in direction order; it needs sorted ones | Little: some AI island cities no longer rank Lighthouse, Seaport and Airport too high |
| #13924 | a leftover test of the two output values: after a city has offered slot 0 every later city is refused | **A human's new, dug up, stolen and captured Great Works go to the closest city with a free slot** instead of the first one in the list; works already placed stay |
| #13920 | after a death `CvUnit::kill` looked for tiles still blockaded, and at the city of the dead unit's own tile | **Kill the unit that blocks your city's tiles and the citizens can work them in the same turn**, not the next one |
| #13939 | the ring at range 4 and 5 was asked with a sight of 2: always empty | On Deity the AI's sentries step out to look around as on other levels; a unit with range 4 that needs a line of sight finds its targets at 4 |

**60.2 The wrong answers on the base, forced by Lua right after a load [L, headless, DLL `7f2c9786` = 6018's take, 2026-12-23, `force_6020.lua`].**

| Save | #13923 (worked out in Lua) | #13924 | #13920: deaths that left a workable tile blocked | #13939: tiles at distance 4 not found |
|---|---|---|---|---|
| HUGE_0350, T350 | 2 of 34 pairs | 250 of 279 | 27 of 38 | 117 of 117 |
| Deity, 22 majors, T163 | 1 of 35 | 272 of 330 | 30 of 35 | 129 of 129 |
| Large, T200 | 2 of 22 | 135 of 217 | 31 of 35 | 238 of 238 |
| S5674LATE, T400 | 2 of 40 | 278 of 303 | 21 of 30 | 172 of 172 |

No Lua function asks the DLL about shared areas, so #13923's column repeats the DLL's unsorted search in Lua; the DLL itself is counted by the probe build. The Deity save holds 460 combat units with a sight of 4 or
more, HUGE_0350 33 and the Large save none. HUGE_0350 and S5674LATE are one game at two turns: not two independent maps.

**60.3 Trap for Lua probes [C, L].** `Plot:CanSeePlot(plot, team, range, direction)` with -1 for "no direction" is wrong: `NO_DIRECTION` is 7 (after `NUM_DIRECTION_TYPES`), the DLL takes -1 as a facing and
reads outside its table of six directions (`CvPlot::shouldProcessDisplacementPlot`); on four saves the answer lost 75 to 84 % of the visible tiles at distance 2. Use `DirectionTypes.NO_DIRECTION`. The function also adds 1 to the range it is given.

**60.4 Built and played, 2026-12-23 [L, headless; x64 `1cbb67c0` from `10518849`, i0 `e1f29910` from `cdad5daf`, base `8889baa8`].** Forced cases on Huge, Deity and Late with the take: #13924, #13920 and #13939 give no
wrong answer, and each count goes to 0 only by its own fix; on Large #13939's tiles are right one by one (238). Saves both ways with 0.1b9h3 and base: pass. D24 tiny and standard: pass. The game from the Deity save is the same
on 32 and 64 bit (T163 to T167, 15 tables). First turn that differs from the base: #13924 Huge 359, Deity 167; #13920 Huge 351, Deity 164, Standard 48; #13939 Deity 166, else none; #13923 none in three games.
Cities that changed owner, base and take: Huge 5 and 4, Deity 1 and 1, Standard 8 and 5: one game an arm, no trend.

**60.5 D24 on a player's save can FAIL by the order of the mods [C].** D24 on the Deity save says FAIL in parts 1 and 3 ("header fields mods") with equal games: the save lists Vox Populi before the Community Patch, the server keeps
that order, the 32-bit test host writes its own. It fails already when the save is loaded and written back with no turn played. The bodies are equal but for the 11 bytes of the DLL version string.

**60.6 A scratch probe must not count on the DLL's unload [L].** Counters written by a static object's destructor were never written in these runs of `VP64Server.exe`; write at every game turn and put the turn into the
file, or a first snapshot reads like a total.

**60.7 Wrong answers counted in the DLL in whole games [L, headless, probe `39abb553`, 2026-12-23 and 24].** Wrong of asked; Deity save T163 to T193, Standard T1 to T200. The probe with no fix plays the base's game and with all four the take's, row for row and
in the save's body.

| PR | Deity, base | Deity, it alone | Deity, all four | Standard, base | Standard, all four |
|---|---|---|---|---|---|
| #13923 | **0 of 142** | 0 of 142 | 0 of 174 | 6 of 27 | 0 of 38 |
| #13924 | 22 of 45 | 0 of 42 | 0 of 47 | 16 of 48 | 0 of 48 |
| #13920, deaths that left a tile blocked | 88 of 156 | 0 of 159 | 0 of 156 | 182 of 325 | 0 of 346 |
| #13939 | 1127 of 1169 | 0 of 927 | 0 of 929 | not asked | not asked |

#13923 fails the rule's Deity line (no wrong answer on the base there) and shows its fault on Standard. With no other fix than #13924 the Deity game has 4 of 137. #13939 matters on Deity only: the Standard game never asks for range 4.

**60.8 Turn time of #13920 and #13939 together: SLOWER on the Deity save by the rule, STOP [L, oldpc, quiet, 2026-12-24, one release-pgo DLL `01813c0d` with both off or on, 16 interleaved rounds an arm, job `20261224-003132-1566`].**

| Save, timed turns | off, s a turn | on | Difference, 95 % | First differing turn |
|---|---|---|---|---|
| Huge, T351 to T358 | 2.610 | 2.514 | -3.71 % (-3.99 to -3.43) | 351 |
| Large, T201 to T210 | 1.513 | 1.498 | -0.97 % (-1.46 to -0.49) | 200 |
| Deity, T164 to T172 | 2.823 | 2.845 | **+0.77 % (+0.64 to +0.89)** | 164 |

No speed gain is claimed from the first two: the arms play different games. Turn by turn the difference swings between -2.5 and +4.2 % on Deity and between -12.8 and +3.8 % on Huge, while the first timed turns are equal within the noise (Deity T164 -0.03 %, T165 +0.14 %) (`per-turn.txt`).
[I] Most of the Deity difference is therefore the other course of the game, not the added code: 60.7's probe counts about 34 ms more in #13920's code and 3 ms more in #13939's over 30 whole Deity turns, near 1 ms a turn or 0.04 % (workstation, build without a profile). Not proven
by the series: a fix alone also changes the game, so a run of each alone does not separate the two either.

Code against course, from the same series [L; `course_6020.py`, all saves in `timing-2026-12-24/course.md`]. **No timed turn has an equal course in the strict sense:** the arms' statistics differ from T351, T200 and T164 on, so in the first timed turn or before it. The nearest thing is how far they have drifted:

| Deity | Statistics tables that differ by then | This turn, 95 % | From T164 to this turn, 95 % |
|---|---|---|---|
| T164 | 1 of 15 (yields of buildings) | -0.03 % (-0.28 to +0.22) | -0.03 % (-0.28 to +0.22) |
| T165 | 1 of 15 | +0.14 % (-0.36 to +0.65) | +0.06 % (-0.23 to +0.34) |
| T166 | 3 of 15 | +2.70 % (+2.47 to +2.93) | +0.98 % (+0.77 to +1.19) |
| T167 | 9 of 15, units too | +0.26 % (+0.09 to +0.43) | +0.80 % (+0.63 to +0.98) |
| T168 | 12 of 15 | -2.49 % (-2.75 to -2.24) | +0.13 % (-0.03 to +0.29) |

For the reading: the two turns with the least drift show no difference, and later turns go both ways. Against it: T166 is already 78 ms slower with three tables apart, and nothing here says why; two turns of one save are little. It stays [I], and the verdict of the rule stays "slower".

**60.9 A quiet job's `--expect-min` is also the earliest moment its end is seen [L].** `tb.py wait` makes no contact before it. 95 min given for a series of 41 min: the GRANT END came 54 min after the job's end. Give the smoke run's own estimate, a little under it.

**60.10 Each fix alone on the Deity save: both SLOWER by the rule [L, oldpc, quiet, 2026-12-24, same DLL `01813c0d`, 16 interleaved rounds an arm, job `20261224-021433-c588`; `alone_6020.py`, `timing-alone-2026-12-24/`].**

| Fix alone | Difference over T164 to T172, 95 % | First differing turn | Timed turns before it | Largest single turns |
|---|---|---|---|---|
| #13920 | +0.31 % (+0.14 to +0.48), 9 ms a turn | 164 | none | T170 +4.24 %, T171 -4.29 % |
| #13939 | +0.68 % (+0.48 to +0.88), 19 ms a turn | 166 | T164 and T165: -0.00 % (-0.36 to +0.35) | T172 +5.32 % |

**#13939 has two timed turns of strictly equal course, and shows no difference in them** (the interval still allows about 0.35 %, half of the measured loss). Most of its loss lies in T171 and T172, five and six turns after the games part. #13920 has no such turn. The two numbers do not add up to the pair's +0.77 %, as three
different games need not. [I] Course, not code, for #13939 with this support; for #13920 only by the probe's count (60.7). The rule's verdict stays "slower" for both.

**60.11 DECIDED: all four are taken (MC #58184, 2026-12-24), as correctness fixes with no speed claim; next pin change, not beta 10.** The verdicts stay on record as measured: #13920 +0.31 % and #13939 +0.68 % slower on the Deity save by the pushed rule, "course, not code" supported but not proven;
#13923's Deity line FAILED (0 of 142) beside the Standard game's 6 of 27 on the base and 0 of 38 with all four. After beta 10's release the code's own cost is measured (proposed ticket in 6020's log); at 0.3 % a turn or more the MC reopens the choice.
Still asked for: the exception for D24 on the Deity save, which fails by the order of the mods only (60.5).

**60.12 Player note (text), NEXT RELEASE, NOT BETA 10.** "Great Works that you create, dig up or capture now go to the closest city with a free slot. When you kill a unit that was blocking a city's tiles, the citizens can work them again in the same turn. On Deity, AI sentries look around as they do on
lower levels. Some AI island cities no longer value Lighthouses, Seaports and Airports too highly."
**Not shown:** multiplayer, the live game's screens, a Huge game from its start.
