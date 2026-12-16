# DLL crash fixes from Vox Populi 5.5 backported onto the 5.4.8 pins (one-off 9087, D286)

One-off 9087 (2026-11-27), decision D286: an installer for Vox Populi 5.4.8 that carries the current patch on beta 4's
5.4.8 DLL pins, with as many upstream DLL crash fixes from 5.4.8..5.5 as apply cleanly. This file is the DLL side only.
Marks: `[C]` read in git or in the source by the worker, `[L]` built or run by the worker, `[I]` inferred.
Times are EST, 2026-11-27.

**Status (2026-11-28, D307: the owner dropped VP 5.4.8):** the 5.4.8 installer is retired unreleased and 9087 is
closed as dropped. The work folder `C:/c5-64bit-work/9087` was removed on 2026-11-28 (17 GB), so every
`C:/c5-64bit-work/9087/...` path below is historical. Kept: only `C:/c5-64bit-work/9087/takew/std/run/src/x64-e11d5b9e`
(353 MB, a plain source copy at e11d5b9ef that lead-0042 asked to use for a 5.4.8 live server; it goes on the MC's word).
The fork's pushed branches `i0-548-backport` (22135340) and `x64-548-backport` (e11d5b9ef) stay as they are.

**Current (2026-12-08, beta 8, ticket 5381):** beta 8's 5.4.8 DLL pair is `i0-548-beta8` / `x64-548-beta8` (section 12):
beta 7's released 5.4.8 DLL commits (the `-beta7c` lines, section 12.1) plus 8 crash fixes from the 5.5 pins of 0.1b7 ->
beta 8. (Was, 2026-12-01: beta 7's `i0-548-beta7` / `x64-548-beta7`, section 11; the installer shipped from `-beta7c`.)

**Earlier (2026-12-01, D355: every major beta ships a 5.4.8 installer again):** beta 7's 5.4.8 DLL branches are
`i0-548-beta7` / `x64-548-beta7` (ticket 5097, section 11): 9087's seven picks re-made under D329 (handle committer, no
cherry-pick lines; the same trees) plus the project's DLL fixes that went into the 5.5 pins since beta 4. Sections 1-10 stay
the record of 9087's survey of upstream 5.4.8..5.5, which section 11 reuses.

Fork clone of this work (removed 2026-11-28): `C:/c5-64bit-work/9087/fork` (`git clone --shared` of the local fork clone; `origin` = our GitHub
fork, `upstream` = LoneGazebo/Community-Patch-DLL). Scripts: `C:/c5-64bit-work/9087/scripts/` (`trymerge.sh`, the
in-memory pick test; `pick.sh`; `build_i0.sh`; `build_x64.sh`). Survey outputs: `C:/c5-64bit-work/9087/survey/`.

## 1. The branches [C, L]

| Branch (fork) | Base | Head | describe | Made as |
|---|---|---|---|---|
| `i0-548-backport` | `i0-0.1b` f33fc46a4 | `22135340518fae724a9c7e28642858c4c967feab` | `Release-5.4.8-58-g2213534051` | base + 7 upstream commits, `git cherry-pick -x`, upstream order |
| `x64-548-backport` | `x64-0.1b` 1b87dd185 | `e11d5b9efc0794f64cd5f138665026dd47827e64` | `Release-5.4.8-87-ge11d5b9efc` | base + the same 7 commits, same order |

`i0-0.1b` is not an ancestor of `x64-0.1b` (two parallel lines with equivalent commits), so the picks were applied to
each branch separately. Every pick applied without a conflict on both, with no hand change (no context fix-up either).
The two seven-commit ranges have the same patch id (`git diff <base> <head> | git patch-id --stable` =
`f5e9d063...` on both) and the same diffstat: 6 files, +248 / -62 (CvCity.cpp, CvEspionageClasses.cpp,
CvHomelandAI.cpp, CvPlayer.cpp, CvTacticalAI.cpp, CvTeam.cpp). The committer of the picks is the neutral identity
`9087 backport <backport@invalid>` (as the fork's `0574 release` commits); the authors are upstream's.

No save-format change [C]: the combined diff touches no `Serialize`/`Read`/`Write`/stream operator, no saved member
and no save version (grep of the diff, 2026-11-27 11:16), so saves stay loadable by the stock 5.4.8 DLL and by beta 4
(D239). No database, XML/SQL, Lua or EXE change: all six files are DLL source.

## 2. Our own fixes [C]

None to backport. `Release-5.5..origin/x64-vp55` is the 25 i0 commits picked from the 0.1b pin plus the three
upstream-shape x64-layer commits, each taken from the pin (`vp55-dll-branches.md` section 2), so the 5.5 line carries
no fix of ours that `x64-0.1b` 1b87dd185 / `i0-0.1b` f33fc46a4 lack. The fork branch `x64-vp55-defer-ai-diplomacy`
(ticket 0786) is a feature behind a define, not a fix: out of scope.

## 3. The picks [C]

In upstream order (the order of `git log --reverse Release-5.4.8..Release-5.5`); fork commits i0 / x64:

| # | Upstream | PR / issue | Subject | i0 | x64 | What it fixes |
|---|---|---|---|---|---|---|
| 1 | 61df6a861 | #13585 #13586 #13587 #13588 | Fix several reported bugs | bcaec081b | 0f32935ac | (a) a shrinking city work range left citizens on plots outside it and a later capture of the city crashed (CvCity/CvPlayer/CvTeam `changeCityWorkingChange`; also fixes the radius-count step for changes of more than one ring); (b) a repeatable tech (Future Tech) completed itself recursively up to a stack overflow when its unlock gave instant science (`CvTeam::setHasTech` processes the tech after it leaves the queue); (c) use after free in `ProcessSpyMissionResult`/`ProcessSpy` when a mission's rewards grant a new spy and reallocate the spy list (pointer re-read); (d) `PlotOpportunisticSettlementMoves` read a unit before its null test (stale unit id) |
| 2 | 536f7928c | #13605 | Look army units up again after the tactical simulation has moved them | 2b351238e | caff0ed03 | `PositionUnitsAroundTarget` and the tactsim helpers kept raw unit pointers across moves they executed; a fallback onto a lone general of the same army deletes it (`kill(false)`) and the next round read freed memory (access violation) |
| 3 | 69dba38ec | #13606 | Check two indices before the espionage AI's mission scoring looks them up | e68ffc414 | c4ef35062 | `getBuildingInfo(NO_BUILDING)` / `getCityEventChoiceInfo(NO_EVENT_CHOICE_CITY)` stop the game; reached only with mod data (no CP/VP mission has these fields) |
| 4 | dc673c353 | #13628 | Fix #13628 | 40e750151 | b24817d59 | prerequisite of #6: total happiness clamped to 0; every city's empire share reset first; a single city gets the share only if eligible (not puppet, razing, resistance or occupied) |
| 5 | 3737ef602 | - | goddammit | 486909fe0 | 8ec944cb3 | compile fix of #4 (removes the second `int iLoop`) |
| 6 | be6b6bd6b | #13636 (issue #13501) | Don't distribute empire happiness when there is none | 2f788bdf0 | 7cfbe6d84 | hang: from 0 (or less) empire happiness with two or more cities the distribution loops ran until the int wrapped (about 2^32 steps) on every happiness recalculation; the 5.4.8 code has the same loops [C, `CvPlayer::DistributeHappinessToCities` at 5.4.8] |
| 7 | b7caba9ba | #13638 | Set up a new city's parts before it is in the city list | 221353405 | e11d5b9ef | a city is in its owner's city list before `init`; a UI-thread read in that gap (score list, `GetScore` -> great works) followed the culture object's null city: "Null pointer exception" (hot seat). The constructor now initialises the sub-objects; `reset` -> `uninit` frees them before `init` sets them up again [C: CvCity::uninit/reset at the pin], so no leak |

Counts: 228 upstream commits (no merges) surveyed by subject; 131 touch DLL source (`.cpp/.h/.inl`), 97 do not
(section 5); of the 131, 20 are already in the pins by patch id (`git cherry`), 3 more by content (232ebaf72,
163febdd7, 80007c418); 7 picked; 101 skipped (section 4). Of the 101 skipped, 65 would merge cleanly as text on both
pins (35 conflict on at least one; 1, the revert b6b8c8603, is empty alone): they were skipped as balance, AI tuning, features, speed-ups, refactors, multiplayer-only or save-format changes,
not for conflicts.

## 4. Every upstream commit with DLL source, and the verdict [C]

Pick test: `scripts/trymerge.sh`, `git -c merge.renames=false merge-tree --write-tree --merge-base=<c>^ <pin> <c>` on each
pin alone (an in-memory cherry-pick; rename detection off, which made it 10 s -> 1.6 s per test). "clean" / "conflict"
below is that test, i0 / x64. "Already" = in the pins: by patch id (`git cherry -v origin/i0-0.1b Release-5.5
Release-5.4.8`, the same 20 on x64-0.1b) or by content (`vp55-dll-branches.md` section 2). "empty" = the pick changes
nothing on the pin. Rows in upstream history order (`git log --reverse`); the date is the author date.

| # | Upstream | Date | PR | Subject | Pick test i0; x64 | Verdict |
|---|---|---|---|---|---|---|
| 1 | 87e3d4ab0 | 2026-09-25 | - | (10-043a) Full Recon Rework https://forums.civfanatics.com/threads/10-043a-full-recon-r... | i0 conflict (CvPlayer.h); x64 conflict (CvPlayer.h, CvUnit.cpp) | skipped: not a fix (balance proposal 10-043a) and needs database changes |
| 2 | 005b669a6 | 2026-10-07 | - | balance fix: yields from level up are no longer given for levels from starting experien... | i0 clean; x64 clean | skipped: balance change (level-up yields) bundled with a heal fix; not a crash fix |
| 3 | c0188334e | 2026-10-13 | - | Fix fresh water depending on plot update order | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 4 | 2bc6d34a1 | 2026-10-16 | - | Fix logical condition in CvTacticalAI.h | i0 empty; x64 empty | already in the pins (patch id; D25 50a389682) |
| 5 | 0052ca818 | 2026-10-29 | - | (11-030) 2 Turns Instead of 5 Turns of Open Borders After Peace | i0 clean; x64 clean | skipped: balance proposal 11-030 |
| 6 | ac3b46ec2 | 2026-10-23 | - | Fix exiting observer mode between turns | i0 clean; x64 clean | skipped: UI behaviour fix (observer mode exit) that needs a new text key (XML) |
| 7 | 232ebaf72 | 2026-11-08 | #13552 | SqliteLogger: don't fsync stats.db on every commit | i0 conflict (SqliteLogger.cpp); x64 conflict (SqliteLogger.cpp) | already in the pins by content (ccfd6dd4d, D35; vp55-dll-branches.md row 19) |
| 8 | cae30372d | 2026-11-08 | #13550 | Fix log format strings and reads of cleared or deleted objects | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 9 | 1a1970551 | 2026-11-08 | #13542 | Avoid double-counting splash kill rewards, a rare condition. | i0 clean; x64 clean | skipped: gameplay fix (splash kill rewards counted twice), not a crash fix |
| 10 | 5b7606f86 | 2026-11-08 | #13548 | Don't read units that city capture has deleted | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 11 | a04eaeb57 | 2026-11-08 | #13551 | Fixing a pillaging heal issue. | i0 clean; x64 clean | skipped: AI behaviour fix (pillage heal) |
| 12 | 01f750b75 | 2026-11-08 | #13549 | Penalise every master who declares war on its vassal | i0 clean; x64 clean | skipped: diplomacy rule fix |
| 13 | b9b797d42 | 2026-11-08 | - | Correct ChangeRecentAssistValue() behavior | i0 clean; x64 clean | skipped: diplomacy behaviour fix |
| 14 | 8669ed4f9 | 2026-11-08 | #13534 | Fix army contact selection across wrapped map seams | i0 clean; x64 clean | skipped: AI targeting fix on wrapped maps |
| 15 | 9b3da47bb | 2026-11-09 | #13488 | Fix stale area effect cache indices when the cache is rebuilt | i0 conflict (CvPlayer.cpp); x64 conflict (CvPlayer.cpp) | skipped: fixes code new in 5.5 (the area-effect unit cache; 5.4.8's UpdateAreaEffectUnits has no index cache); conflict |
| 16 | 536232ddb | 2026-11-09 | #13496 | Give tactical sim copies their parent's capacity, not its exact size | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 17 | d24ff1eb7 | 2026-11-09 | #13495 | Fix plotDistance undercounting long distances on wrapping maps | i0 clean; x64 clean | skipped: distance rule fix (changes AI/gameplay distances), not a crash fix |
| 18 | 7c9a724ff | 2026-11-09 | #13481 | Fix city order queue corruption when a finished building is granted for free | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 19 | 6cc672569 | 2026-11-08 | #13474 | Keep the cached trade route counts in step with the routes | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 20 | c8a44ba35 | 2026-11-08 | #13468 | Correct AI damage estimates for air attacks and quick estimates | i0 clean; x64 clean | skipped: AI damage estimate fix |
| 21 | c094e12f0 | 2026-10-19 | - | Set the current visibility player on every machine in updateMoves | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 22 | ff578c1a3 | 2026-10-19 | - | Flip a human's delayed visibility the same way on every machine | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 23 | d49ce8fc7 | 2026-11-08 | #13447 | Release the per-turn map state log after writing it | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 24 | 4a5f7e841 | 2026-11-08 | #13466 | Cast container sizes to int before subtracting | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 25 | dcc703818 | 2026-11-09 | #13472 | [game-locking bug] Fix condition for blocking active spy missions | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 26 | 71de947eb | 2026-11-08 | #13421 | Free the scratch state of expanded positions in the tactical simulation | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 27 | 34210e4d1 | 2026-11-08 | #13423 | Pathfinding improvements. | i0 clean; x64 clean | skipped: path finding rework (refactor and behaviour), not a fix |
| 28 | e862ebfa2 | 2026-11-08 | #13494 | Seed a city's air strike defence roll with the attacker | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 29 | 30a2349ed | 2026-11-08 | #13527 | Load the espionage AI's per-civ counters into place | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 30 | aadd21563 | 2026-11-08 | #13533 | Name the DLC packages behind a failed database query | i0 clean; x64 clean | skipped: logging of failed database queries, not a fix |
| 31 | 3242caf43 | 2026-11-08 | #13525 | SqliteLogging InstantYield table changes: Break out "Instant" instant yield into its tr... | i0 clean; x64 clean | skipped: statistics logging feature |
| 32 | 42b5034eb | 2026-11-08 | #13528 | Compute research turns left in 64 bits | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 33 | a7c0b608e | 2026-11-08 | #13521 | Diplomacy events logging | i0 clean; x64 conflict (CvTeam.cpp) | skipped: logging feature |
| 34 | 8ffa7b023 | 2026-11-08 | #13452 | Move sync var desync logging out of the CvSyncVar template | i0 clean; x64 clean | skipped: logging refactor |
| 35 | 1cc990300 | 2026-11-08 | #13366 | Recognize attacks followed by bookkeeping when placing support units. | i0 clean; x64 clean | skipped: AI behaviour fix (support unit placement) |
| 36 | 1dc8cd7ff | 2026-11-08 | #13448 | Crash output consolidation | i0 clean; x64 conflict (CvGlobals.cpp) | skipped: crash handler output feature, not a fix of a crash |
| 37 | d739398d8 | 2026-11-09 | #13498 | Let Lebensraum keep the tiles of cities destroyed in One City Challenge | i0 clean; x64 clean | skipped: gameplay rule fix (Lebensraum in OCC) |
| 38 | dae4c612e | 2026-11-09 | #13489 | lua things | i0 conflict (Lua/CvLuaSupport.h); x64 conflict (Lua/CvLuaSupport.h) | skipped: Lua API feature (#13489) |
| 39 | ca365432f | 2026-11-09 | #13486 | Invert active state checks for linker events | i0 clean; x64 clean | skipped: event requirement text/logic fix, not a crash fix |
| 40 | fb558e871 | 2026-09-27 | - | Add belief names in religion notifications | i0 clean; x64 clean | skipped: notification text |
| 41 | df81636be | 2026-09-27 | - | Workers put more emphasis on faith when the player doesn't have a pantheon yet | i0 conflict (CvBuilderTaskingAI.cpp); x64 conflict (CvBuilderTaskingAI.cpp) | skipped: AI tuning |
| 42 | d9ca57073 | 2026-09-27 | - | Minor AI fix; fix incorrect highlighting in Grand Strategy Guess log | i0 clean; x64 clean | skipped: AI and logging fix |
| 43 | 1e987e262 | 2026-09-27 | - | Fix CP Dance of the Aurora giving Faith on Tundra tiles with forests | i0 clean; x64 clean | skipped: gameplay rule fix |
| 44 | 5ef9cd4d5 | 2026-09-27 | - | Religion AI rework | i0 conflict (CvReligionClasses.cpp); x64 conflict (CvReligionClasses.cpp) | skipped: religion AI rework |
| 45 | 096ece3e8 | 2026-11-08 | #13513 | Skip building an unread tooltip in IsBuildingLocalResourceValid | i0 clean; x64 clean | skipped: speed-up (unread tooltip), not a fix |
| 46 | eb13c66a9 | 2026-11-09 | #13529 | Return real population in 64 bits | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 47 | 9a52f6975 | 2026-11-09 | #13530 | Give saved members a starting value; return the unit name, not a copy | i0 empty; x64 empty | already in the pins (patch id; batch 1) |
| 48 | 88400faf4 | 2026-11-10 | #13555 | Don't copy Lua pointer links when copying game objects | i0 conflict (include/CvStructs.h); x64 conflict (include/CvStructs.h) | skipped: fixes code new in 5.5 (AutoInvalidatedPointer links, #13489; the pins have no AutoInvalidatedPointer) |
| 49 | aa2ed5f78 | 2026-11-09 | #13526 | Apply the low-HP city comparison only to city targets | i0 clean; x64 clean | skipped: AI attack scoring fix |
| 50 | 2b8fb7e73 | 2026-11-09 | #13524 | Count buildings of a class only when the event choice changes its yields | i0 clean; x64 clean | skipped: event yield fix (gameplay) |
| 51 | dc8f9f693 | 2026-11-10 | - | Optimize UpdateHappinessFromBuildingClasses() | i0 clean; x64 clean | skipped: speed-up |
| 52 | e9f87df79 | 2026-11-10 | #13428 | Add worker planner and improve builder AI planning | i0 conflict (CvBuilderTaskingAI.cpp, Lua/CvLuaEnums.cpp); x64 conflict (CvBuilderTaskingAI.cpp, CvHomelandAI.cpp, Lua/CvLuaEnums.cpp) | skipped: builder AI rework (feature) |
| 53 | 19720c3d3 | 2026-11-10 | - | Visit only same-plot directives in the builder filters | i0 conflict (CvBuilderTaskingAI.cpp, CvCity.cpp); x64 conflict (CvBuilderTaskingAI.cpp, CvCity.cpp) | skipped: builder AI change on top of e9f87df79 |
| 54 | 65e6d4814 | 2026-11-10 | #13515 | Skip the line-of-sight test for empty plots in canRangeStrikeAt | i0 clean; x64 clean | skipped: speed-up |
| 55 | 2534675d6 | 2026-11-10 | #13514 | Pre-check the unit loop in changeVisibilityCount | i0 clean; x64 clean | skipped: speed-up |
| 56 | a0691e3c8 | 2026-11-10 | #13499 | Fix level-up yields and only exclude recon starting XP from them | i0 conflict (CvUnit.cpp); x64 conflict (CvUnit.cpp) | skipped: gameplay fix (level-up yields) |
| 57 | 8090687fc | 2026-11-10 | - | Remove the +100% cap on growth from local happiness | i0 clean; x64 clean | skipped: balance (growth cap) |
| 58 | 6a0ed3315 | 2026-11-11 | #13560 | Keep the upgrade era an int | i0 clean; x64 clean | skipped: C++26 compile fix, no behaviour change |
| 59 | 77552d429 | 2026-11-10 | #13556 | Fix the new clang warnings since the last cleanup (precedence, missing breaks, init order) | i0 clean; x64 clean | skipped: warning cleanup with gameplay effects (missing breaks, init order), 340 lines; not a crash fix in the shipped data paths |
| 60 | 92a85e523 | 2026-11-11 | #13396 | Add a small lookup cache to TContainer::Get on the game core thread | i0 conflict (CvGame.cpp); x64 conflict (CvGame.cpp) | skipped: speed-up (TContainer lookup cache) |
| 61 | 50642e29a | 2026-11-10 | #13531 | Send the EXE only the active player's trade route visuals | i0 clean; x64 clean | skipped: EXE visuals speed-up |
| 62 | 6c80fa023 | 2026-11-11 | #13379 | Make EXE interop easier to add and change | i0 conflict (Lua/CvLuaSupport.cpp); x64 conflict (CvDllGame.cpp, Lua/CvLuaSupport.cpp) | skipped: EXE interop refactor |
| 63 | 81e85bb5f | 2026-11-11 | #13454 | Happiness from foreign followers generalization | i0 conflict (CvReligionClasses.cpp); x64 conflict (CvReligionClasses.cpp) | skipped: belief feature generalisation |
| 64 | 0fdb7b06c | 2026-10-06 | - | (11-004) Difficult Vassalage | i0 clean; x64 clean | skipped: balance proposal |
| 65 | ed6a969f4 | 2026-10-08 | - | (11-071) Ceremonial Burial nerf | i0 conflict (CvReligionClasses.cpp); x64 conflict (CvReligionClasses.cpp) | skipped: balance proposal |
| 66 | cbd0edc12 | 2026-10-09 | - |  (11-025a) Fewer Diplomatic Opinion Modifiers tweaks | i0 clean; x64 clean | skipped: balance proposal |
| 67 | 50d862603 | 2026-10-10 | - | (11-066/067/068b) Spy Mission Era Scaling Alternative | i0 clean; x64 clean | skipped: balance proposal |
| 68 | e7b36f111 | 2026-10-11 | - | (11-013) Increase Influential Tourism Threshold | i0 clean; x64 clean | skipped: balance proposal |
| 69 | 1570a3bc0 | 2026-10-26 | - | Address incorrect counting of owned policies in lua | i0 clean; x64 clean | skipped: Lua policy count fix (UI numbers), not a crash fix |
| 70 | ff3c2c273 | 2026-10-18 | - | (11-055) Reduce City Conquer Yield Scaling | i0 clean; x64 clean | skipped: balance proposal |
| 71 | 46622badb | 2026-11-10 | #13407 | Implement (11-002) General Tourism Reduction | i0 clean; x64 clean | skipped: balance proposal 11-002 |
| 72 | a26c3c7d4 | 2026-11-11 | #13433 | (11-054a) Remove authority border growth yields era scaling https://forums.civfanatics.... | i0 conflict ((2) Vox Populi/Database Changes/Text/en_US/Policies/PolicyTextChanges.sql); x64 conflict ((2) Vox Populi/Database Changes/Text/en_US/Policies/PolicyTextChanges.sql) | skipped: balance proposal 11-054a |
| 73 | dde15030d | 2026-11-11 | #13432 | (11-065) All puppets and cities can swap worked tiles https://forums.civfanatics.com/th... | i0 conflict (CvCityCitizens.cpp); x64 conflict (CvCityCitizens.cpp) | skipped: balance proposal 11-065 |
| 74 | 2d816b046 | 2026-11-11 | #13565 | Initialize the era-scaling great person expended yield table | i0 clean; x64 clean | skipped: fixes code new in 5.5 (ed6a969f4's era-scaling table m_ppiGreatPersonExpendedYieldEraScaling; the text merges, but the member does not exist at 5.4.8) |
| 75 | 8caa2d5a1 | 2026-11-11 | - | Cleanup | i0 conflict ((1) Community Patch/Database Changes/NewCustomModOptions.xml); x64 conflict ((1) Community Patch/Database Changes/NewCustomModOptions.xml) | skipped: cleanup of a 5.5 option |
| 76 | 745adf954 | 2026-11-11 | #13566 | Add the missing homeland move name for opportunity attacks | i0 empty; x64 empty | already in the pins (patch id; batch 3 9cf38e3ad) |
| 77 | ba8aafdca | 2026-11-13 | #13570 | Clear the DLL's Lua finalizers before the DLL is unloaded | i0 conflict (CvGameCoreDLL.cpp, Lua/!CvLuaApiInstanceTemplates.h, Lua/CvLuaSupport.cpp, Lua/CvLuaSupport.h); x64 conflict (CvGameCoreDLL.cpp, Lua/!CvLuaApiInstanceTemplates.h, Lua/CvLuaSupport.cpp, Lua/CvLuaSupport.h) | skipped: conflict on both (4 files; builds on #13489's Lua userdata); crash at quit/mod switch only |
| 78 | 163febdd7 | 2026-11-16 | #13569 | Fix the counterspy crash in LogSpyStatus, and let the AI pick a focus left open | i0 conflict (CvEspionageClasses.cpp); x64 conflict (CvEspionageClasses.cpp) | already in the pins by content (040b063ea, the counterspy null test); the rest is an AI focus change; conflict |
| 79 | 64c2b1e53 | 2026-11-16 | #13573 | Fill the notification for a civilian killed instead of captured | i0 empty; x64 empty | already in the pins (patch id; batch 2 1fed984cd) |
| 80 | 80007c418 | 2026-11-16 | #13574 | Stop AI logging from changing the game | i0 conflict (CvPlayer.cpp, CvTacticalAI.cpp); x64 conflict (CvPlayer.cpp, CvTacticalAI.cpp) | already in the pins by content (6d2e0954a d96de0bbf c7e1af934, bug 0103) |
| 81 | 491b1276f | 2026-11-16 | #13577 | Measure both sides of a war at each player's turn start | i0 clean; x64 clean | skipped: AI war measurement change |
| 82 | 8cab3562d | 2026-11-16 | #13476 | Don't update war damage when an AI greets a human | i0 clean; x64 clean | skipped: diplomacy behaviour |
| 83 | 912578c4f | 2026-11-16 | #13579 | Use the gift rule for both owners when a gifted plot changes hands | i0 clean; x64 clean | skipped: gameplay rule (gifted plots) |
| 84 | 1db1abdc8 | 2026-11-16 | #13583 | Judge crash-time address space by the largest free block overall, not below 2 GB | i0 clean; x64 conflict (CvGlobals.cpp) | skipped: crash handler diagnostics only |
| 85 | 1fb49429f | 2026-11-16 | #13581 | Remove the old Palace model from a captured capital | i0 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h); x64 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h) | skipped: visual fix through new EXE interop (CvExe.cpp) |
| 86 | 62c77de6f | 2026-11-17 | #13491 | cleanup | i0 conflict ((1) Community Patch/Community Patch.civ5proj, (1) Community Patch/Database Changes/FixTypeConstraints.sql, (1) Community Patch/LUA/CityView.lua, (2) Vox Populi/Database Changes/AI/BuildingFlavorSweeps.sql, (2) Vox Populi/Database Changes/Art/ImprovementArtChanges.sql, (2) Vox Populi/Database Changes/Art/UnitArtChanges.sql, (2) Vox Populi/Database Changes/Beliefs/EnhancerChanges.sql, (2) Vox Populi/Database Changes/City/Buildings/BuildingChanges.sql, (2) Vox Populi/Database Changes/City/Buildings/BuildingChanges2.sql, (2) Vox Populi/Database Changes/City/Buildings/NewBuildings.xml, (2) Vox Populi/Database Changes/Civilizations/Austria.sql, (2) Vox Populi/Database Changes/Civilizations/Carthage.sql, (2) Vox Populi/Database Changes/Civilizations/Shoshone.sql, (2) Vox Populi/Database Changes/Civilizations/StartBiasSweeps.sql, (2) Vox Populi/Database Changes/Policies/Artistry.sql, (2) Vox Populi/Database Changes/Policies/Tradition.sql, (2) Vox Populi/Database Changes/Text/en_US/Beliefs/NewBeliefText.xml, (2) Vox Populi/Database Changes/Text/en_US/City/NewBuildingText.xml, (2) Vox Populi/Database Changes/Text/en_US/Civilizations/NewCivilizationText.xml, (2) Vox Populi/Database Changes/Text/en_US/UnitPromotions/NewPromotionText.xml, (2) Vox Populi/Database Changes/Text/en_US/UnitPromotions/PromotionTextChanges.sql, (2) Vox Populi/Database Changes/Text/en_US/WorldMap/ImprovementTextChanges.sql, (2) Vox Populi/Database Changes/UnitPromotions/PrePromotionChanges.sql, (2) Vox Populi/Database Changes/UnitPromotions/PromotionDisplaySweeps.sql, (2) Vox Populi/Database Changes/Units/UnitChanges.sql, (2) Vox Populi/Database Changes/WorldMap/Improvements/BuildChanges.sql, (2) Vox Populi/Database Changes/WorldMap/Improvements/ImprovementChanges.sql, CvTeam.cpp); x64 conflict ((1) Community Patch/Community Patch.civ5proj, (1) Community Patch/Database Changes/FixTypeConstraints.sql, (1) Community Patch/LUA/CityView.lua, (2) Vox Populi/Database Changes/AI/BuildingFlavorSweeps.sql, (2) Vox Populi/Database Changes/Art/ImprovementArtChanges.sql, (2) Vox Populi/Database Changes/Art/UnitArtChanges.sql, (2) Vox Populi/Database Changes/Beliefs/EnhancerChanges.sql, (2) Vox Populi/Database Changes/City/Buildings/BuildingChanges.sql, (2) Vox Populi/Database Changes/City/Buildings/BuildingChanges2.sql, (2) Vox Populi/Database Changes/City/Buildings/NewBuildings.xml, (2) Vox Populi/Database Changes/Civilizations/Austria.sql, (2) Vox Populi/Database Changes/Civilizations/Carthage.sql, (2) Vox Populi/Database Changes/Civilizations/Shoshone.sql, (2) Vox Populi/Database Changes/Civilizations/StartBiasSweeps.sql, (2) Vox Populi/Database Changes/Policies/Artistry.sql, (2) Vox Populi/Database Changes/Policies/Tradition.sql, (2) Vox Populi/Database Changes/Text/en_US/Beliefs/NewBeliefText.xml, (2) Vox Populi/Database Changes/Text/en_US/City/NewBuildingText.xml, (2) Vox Populi/Database Changes/Text/en_US/Civilizations/NewCivilizationText.xml, (2) Vox Populi/Database Changes/Text/en_US/UnitPromotions/NewPromotionText.xml, (2) Vox Populi/Database Changes/Text/en_US/UnitPromotions/PromotionTextChanges.sql, (2) Vox Populi/Database Changes/Text/en_US/WorldMap/ImprovementTextChanges.sql, (2) Vox Populi/Database Changes/UnitPromotions/PrePromotionChanges.sql, (2) Vox Populi/Database Changes/UnitPromotions/PromotionDisplaySweeps.sql, (2) Vox Populi/Database Changes/Units/UnitChanges.sql, (2) Vox Populi/Database Changes/WorldMap/Improvements/BuildChanges.sql, (2) Vox Populi/Database Changes/WorldMap/Improvements/ImprovementChanges.sql, CvTeam.cpp) | skipped: cleanup |
| 87 | 499b958b4 | 2026-11-17 | #13582 | clang-tidy fixes | i0 conflict (CvBuilderTaskingAI.cpp, CvDatabaseUtility.cpp, CvGameCoreUtils.cpp, CvReligionClasses.cpp, CvTradeClasses.cpp, Exe/CvExeSymbols.cpp, Lua/CvLuaCity.cpp, Lua/CvLuaGame.cpp, Lua/CvLuaPlayer.cpp); x64 conflict (CvBuilderTaskingAI.cpp, CvDatabaseUtility.cpp, CvGameCoreUtils.cpp, CvReligionClasses.cpp, CvTradeClasses.cpp, Exe/CvExeSymbols.cpp, Lua/CvLuaCity.cpp, Lua/CvLuaGame.cpp, Lua/CvLuaPlayer.cpp) | skipped: clang-tidy cleanup |
| 88 | c722e8ea2 | 2026-11-17 | #13517 | Stop counting safe plots once a unit has one in the tactsim root prunes | i0 clean; x64 clean | skipped: speed-up |
| 89 | 46048984f | 2026-11-17 | #13520 | Flood the distance-to-target maps breadth-first instead of with the step finder | i0 clean; x64 clean | skipped: AI speed-up/rework |
| 90 | 0cdfa28b6 | 2026-11-17 | - | Fix several bugs including 13584 | i0 clean; x64 clean | skipped: reverted by b6b8c8603 |
| 91 | b6b8c8603 | 2026-11-17 | - | Revert "Fix several bugs including 13584" | i0 empty; x64 empty | skipped: revert of 0cdfa28b6 |
| 92 | 91c018a68 | 2026-11-17 | #13487 | Avoid unnecessary path searches during homeland unit selection | i0 clean; x64 clean | skipped: speed-up |
| 93 | 45d67349c | 2026-11-17 | #13485 | Small optimizations. | i0 clean; x64 clean | skipped: speed-up |
| 94 | f540b6889 | 2026-11-17 | - | Refactor targeting code for several units | i0 conflict (CvPlayerAI.cpp); x64 conflict (CvPlayerAI.cpp) | skipped: refactor of targeting code |
| 95 | 3a511df0f | 2026-11-17 | - | Fix build errors | i0 conflict (CvPlayerAI.cpp); x64 conflict (CvPlayerAI.cpp) | skipped: build fixes of f540b6889 |
| 96 | 61df6a861 | 2026-11-18 | - | Fix several reported bugs | i0 clean; x64 clean | **picked** as bcaec081b / 0f32935ac (section 3) |
| 97 | fe3ec84e4 | 2026-11-20 | #13610 | Default the Lua IsHuman reason to the C++ default | i0 clean; x64 clean | skipped: Lua API default (IsHuman reason) with an AI_CONTROL option; UI behaviour, not a crash in the DLL |
| 98 | 70057b94e | 2026-11-21 | #13578 | Stop rewarding the tactical AI for ending a unit's turn in place | i0 clean; x64 clean | skipped: AI tuning |
| 99 | ace4d4dac | 2026-11-21 | #13596 | Move a unit to its new plot when a sync check corrects its position | i0 clean; x64 clean | skipped: multiplayer sync-check correction (CvSerialize.h) |
| 100 | 5de56decb | 2026-11-21 | #13597 | Repair garrison links after a partial sync check correction | i0 clean; x64 clean | skipped: multiplayer sync-check correction |
| 101 | cc72047dd | 2026-11-21 | #13601 | Use path distance when deciding which units approach a positioning target | i0 clean; x64 clean | skipped: AI behaviour |
| 102 | 536f7928c | 2026-11-21 | #13605 | Look army units up again after the tactical simulation has moved them | i0 clean; x64 clean | **picked** as 2b351238e / caff0ed03 (section 3) |
| 103 | 69dba38ec | 2026-11-21 | #13606 | Check two indices before the espionage AI's mission scoring looks them up | i0 clean; x64 clean | **picked** as e68ffc414 / c4ef35062 (section 3) |
| 104 | 75ec5ee85 | 2026-11-21 | #13612 | Value strategic resource buildings in 64 bits | i0 clean; x64 clean | skipped: AI deal value overflow (changes AI deals), not a crash |
| 105 | 3880faf7c | 2026-11-21 | #13616 | Don't draw a ruins model over a live city after loading | i0 clean; x64 clean | skipped: visual fix (ruins model after load), not a crash |
| 106 | 0e0b2de73 | 2026-11-21 | #13604 | Pillage fixes | i0 conflict (CvUnit.cpp); x64 conflict (CvUnit.cpp) | skipped: pillage gameplay fixes |
| 107 | 08a66c544 | 2026-11-22 | #13619 | Remove the annexed city-state yields when the capital moves | i0 clean; x64 clean | skipped: gameplay fix |
| 108 | 2f2cd96f2 | 2026-11-22 | #13620 | Keep the whole turn's science as overflow when no tech is set | i0 clean; x64 clean | skipped: gameplay fix |
| 109 | 0d7a8d906 | 2026-11-22 | #13614 | Update the EXE addresses to the November 2026 Steam update | i0 conflict (Exe/CvExeAddresses.h, Exe/CvExeBuild.cpp); x64 conflict (Exe/CvExeAddresses.h, Exe/CvExeBuild.cpp) | skipped: EXE addresses of the 5.5 interop (not in the pins) |
| 110 | 4d4373e8f | 2026-11-22 | #13387 | Enable FireTuner in multiplayer games | i0 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h, Lua/CvLuaExe.cpp, Lua/CvLuaExe.h, LuaCATS/Exe.d.lua); x64 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h, Lua/CvLuaExe.cpp, Lua/CvLuaExe.h, LuaCATS/Exe.d.lua) | skipped: FireTuner feature |
| 111 | 2cc87e536 | 2026-11-23 | #13626 | Let traits choose the art of their embarked units | i0 clean; x64 clean | skipped: feature |
| 112 | a82a49797 | 2026-11-23 | #13627 | Keep counters derived from unsynced state when a sync check disagrees | i0 clean; x64 clean | skipped: multiplayer sync-check (CvSerialize.h) |
| 113 | c8da2b288 | 2026-11-23 | #13629 | Reset the Shift+Enter flag at the turn roll | i0 clean; x64 clean | skipped: UI turn flow fix (Shift+Enter flag), not a crash |
| 114 | 773ac2ccf | 2026-11-23 | #13630 | Name the pressuring player's ideology in civil unrest statements | i0 clean; x64 clean | skipped: text argument |
| 115 | dc673c353 | 2026-11-22 | #13628 | Fix #13628 | i0 clean; x64 clean | **picked** as 40e750151 / b24817d59 (section 3) |
| 116 | 3737ef602 | 2026-11-22 | - | goddammit | i0 clean; x64 clean | **picked** as 486909fe0 / 8ec944cb3 (section 3) |
| 117 | be6b6bd6b | 2026-11-23 | #13636 | Don't distribute empire happiness when there is none | i0 conflict (CvPlayer.cpp); x64 conflict (CvPlayer.cpp) | **picked** as 2f788bdf0 / 7cfbe6d84 (section 3); conflicts on the pin alone, applies cleanly after dc673c353 and 3737ef602 (its context) |
| 118 | 3a0f92f7d | 2026-10-07 | - | Grow the engine's UI draw buffers from Lua | i0 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h, Lua/CvLuaExe.cpp, Lua/CvLuaExe.h, LuaCATS/Exe.d.lua); x64 conflict (Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h, Lua/CvLuaExe.cpp, Lua/CvLuaExe.h, LuaCATS/Exe.d.lua) | skipped: EXE interop feature with Lua (5.5 interop) |
| 119 | e2cf4fd70 | 2026-11-22 | - | Update the UI command stream addresses to the November 2026 Steam update | i0 conflict (Exe/CvExeAddresses.h); x64 conflict (Exe/CvExeAddresses.h) | skipped: EXE addresses (5.5 interop) |
| 120 | d1022016b | 2026-10-03 | - | Lay out map graphics in budgeted batches so the engine's event stream cannot overflow | i0 conflict (CvGame.cpp, CvMap.cpp, Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h); x64 conflict (CvGame.cpp, CvMap.cpp, Exe/CvExe.cpp, Exe/CvExe.h, Exe/CvExeAddresses.h, Exe/CvExeApi.cpp, Exe/CvExeApi.h) | skipped: EXE event-stream batching with Lua/XML (5.5 interop); the patch has its own guards |
| 121 | 7b6123203 | 2026-11-22 | - | Update the event stream addresses to the November 2026 Steam update | i0 conflict (Exe/CvExeAddresses.h); x64 conflict (Exe/CvExeAddresses.h) | skipped: EXE addresses (5.5 interop) |
| 122 | d8a9c099f | 2026-11-23 | #13635 | Speed up plot lookups in tactical AI searches | i0 clean; x64 clean | skipped: speed-up |
| 123 | 5b3647a74 | 2026-11-23 | #13536 #13603 | Fix #13536 Fix #13603 | i0 clean; x64 clean | skipped: needs XML/SQL (custom mod options, text) |
| 124 | 196944e78 | 2026-11-23 | #13639 | (11-065) Puppets only borrow tiles nobody works | i0 conflict (CvCityCitizens.cpp); x64 conflict (CvCityCitizens.cpp) | skipped: balance proposal 11-065 |
| 125 | b7caba9ba | 2026-11-24 | #13638 | Set up a new city's parts before it is in the city list | i0 clean; x64 clean | **picked** as 221353405 / e11d5b9ef (section 3) |
| 126 | d88c1c80f | 2026-11-23 | - | Fix CityStateGrowth handicap values | i0 clean; x64 clean | skipped: data |
| 127 | e56bb20ca | 2026-11-24 | #13644 | Don't report leftover diplomacy requests at the turn change in network games | i0 clean; x64 clean | skipped: network-game diplomacy request report |
| 128 | 871c6f979 | 2026-11-24 | #13640 | Damage every unit and city in a nuclear blast, not only the first 32 | i0 conflict (CvUnitCombat.cpp); x64 conflict (CvUnitCombat.cpp) | skipped: conflict on both (CvUnitCombat.cpp); changes CvCombatInfo's layout (the EXE/proxy boundary); the crash half is reachable only by Lua Plot:NukeExplosion or a mod meltdown |
| 129 | 0848d52cc | 2026-11-24 | #13643 | Give each player's cities, units and armies IDs from its own counter | i0 clean; x64 clean | skipped: save format (new saved counter per player) |
| 130 | 81cdd51d1 | 2026-11-24 | #13646 | Remove a promotion's invisibility when the unit loses the promotion | i0 clean; x64 clean | skipped: gameplay fix (promotion invisibility) |
| 131 | b0bce8c2f | 2026-11-24 | - | 5.5 Release | i0 conflict ((1) Community Patch/(1) Community Patch (v 152).modinfo); x64 conflict ((1) Community Patch/(1) Community Patch (v 152).modinfo) | skipped: the 5.5 release commit (version numbers) |

Method note (2026-11-27, about 25 min lost): a pick test by `cherry-pick --no-commit` plus `reset --hard` in a
worktree took about 20 s per commit on this machine (3,000-file resets), and `git merge-tree` with rename detection on
took about 10 s; with `-c merge.renames=false` it is 1.6 s (idle machine). Also: stopping a background Bash task
does not stop the script it started; check for leftover `bash.exe` processes before rerunning a script that writes the
same output file.

## 5. Commits without DLL source (97) [C]

Not in scope (data, text, art, Lua UI, CI, build scripts). Their subjects were read; none is a DLL fix. Lua-only
crash or error fixes among them, for the patch side of 9087 to judge (not taken here):

Shipped anyway, by the installer [L, 2026-11-27 16:5x, the 9087 TEST installer's notice.txt]: 475bd4997, aa7a29b38 and
14d16fa3d are rows of `tools/installer/vp_lua_fixes.tsv` (ticket 0638, D225), whose fixed Lua files every installer
lays for VP 5.4.8 (16 files); c5e9bfb17, 9ae8d21e3 are not shipped.

| Upstream | PR | Subject | Note |
|---|---|---|---|
| 475bd4997 | #13463 | Fix crash when loading a game from within a game | DiploCorner, NotificationPanel, Squads Lua |
| aa7a29b38 | #13539 | Fix ClearHexHighlights crashing maps wider than 181 | the EXE clears width x width plots of its 32,768-plot grid; Lua call sites changed |
| 14d16fa3d | #13467 | Step CPK database queries to the end | open statements block a database rebuild (missing columns after loading a save with another DLC list) |
| c5e9bfb17 | #13613 | Don't build the EUI plot tooltip while the game core updates | EUI tooltip read a city deleted by a capture (#13371) |
| 9ae8d21e3 | #13608 | Check the policy screen's player before using it | Lua error, not a crash |
| a946ceb2a | #13562 | Fix the clang Release DLL crashing on mod load | `build_vp_clang_sdk.py` and CI only; our builds use `build_vp_clang.py` (runbook 1.9), not affected [I] |
| 9deb40fbf | - | Clear the recorded /MP mutex handle in CvWorldBuilderMapWin32.lib | a link hang of MSVC LTCG on Windows 11 24H2; binary library, build tool only |

## 6. Compile checks [L]

Both from detached worktrees of the pushed heads, one at a time, with `C5_JOB_OWNER=9087 C5_QUIETLOCK_WHO=9087`.

**32-bit (i0), release** (runbook 1.9, Git Bash form; `scripts/build_i0.sh`, log `survey/build_i0.log`): from
`C:/c5-64bit-work/9087/build-i0` (detached at 22135340518f),
`PATH="/c/Program Files/LLVM/bin:$PWD:$PATH" python -I <repo>/perf/quietlock/quietlock.py run --who 9087 --what "9087 i0
backport compile" -- python build_vp_clang.py --config release`. 11:12:19-11:22:30, exit 0 (the quietlock run and the
build); PCH 20 s, sources 250 s, link 321 s (LTO); 0 lines with `warning:` in the log. Version string
`"Release-5.4.8-58-g2213534051 Clean"`. `clang-output/Release/CvGameCore_Expansion2.dll` 17,157,632 B, SHA-256
`05a53c216e56e24338a5b6cd333b1fb07d687fd620b74a5e37e26b85cfd0e024` (beta 4's `release-v548` is 17,154,048 B: +3,584 B).
This build is a compile check: the take builds the shipped DLL.

**x64, fast (no LTO)** (runbook 1.8; `scripts/build_x64.sh`, log `survey/build_x64.log`): from the repository worktree,
`python -I -X utf8 tools/x64-dll/build.py --src C:/c5-64bit-work/9087/build-x64 --unlocked --config fast --shorten --stubs
C:/c5-64bit-work/keep/pins-0.1b/deps-x64-release/stubs --out C:/c5-64bit-work/9087/dll-fast` (build.py's own gate).
`--shorten` was added to the brief's command: the narrowing gate runs only with it. 11:28:41-11:32:36, exit 0; clang-cl
19.1.7, lld-link 19.1.7; marker defines VP64_HIDDEN_EMBARK, VP64_SPEED_DANGER, VP64_SPEED_DANGER_DG7; 0 errors, 0
unresolved; timings vcvars 69 s, PCH 18 s, compile 137 s, link 1.5 s. Version string `"Release-5.4.8-87-ge11d5b9efc
Clean"`. DLL 23,547,904 B, SHA-256 `1015bef6cd513ed25ac5287ab24b739ec40ae34a103c2ada51702fc27bae58b4`. **Narrowing gate
(release rows of `tools/x64-dll/narrowing-baseline.tsv`): 794 unique `-Wshorten-64-to-32` sites, baseline 808, 0 new,
14 gone** (the 14 are 5.5-only rows of the union baseline; the pin itself had 794 [I, the 0.1b gate in deps/dll.lock's
history]). The picks add no narrowing site.

The push: `git -C C:/c5-64bit-work/9087/fork push origin i0-548-backport x64-548-backport` at 11:33, both new
branches; `git ls-remote` shows the heads of section 1.

## 7. Not done

- Not run in a game: no load of a 5.4.8 save, no autoplay, no identity run against the pin. The picks change game
  results on purpose (#1 city work range and repeat-tech order, #4 happiness clamp and capital eligibility, #2 only when a
  unit was deleted mid-move), so a pin identity check against beta 4 is expected to differ once one of those paths runs.
- No release (LTO) link of the x64 DLL and no PGO build: the take does them.
- Lua-only fixes (section 5): not on the DLL branches; three are shipped by the installer's Lua fix table (section 5).
- Multiplayer-only fixes (sync-check repair, network diplomacy) and the per-player ID counter (0848d52cc, a save-format
  change) were not taken by rule.

## 9. The patch side of a 5.4.8 build (one-off 9087, added by the one-off itself)

The patch builds for 5.4.8 from main with `C5_VP_RELEASE=5.4.8` (research/06-tooling-and-workflows/release-builds.md
section 8): `deps/vp-5.4.8/dll.lock` and `i0.lock` name the two branches above (re-pinned 2026-11-27; x64 fingerprint
v1 ef45a7cf...410c, 479 files), `proxy/model-vp-5.4.8` holds the 5.4.8 model. At e11d5b9ef the purity derivation keeps
all 169 audited rows (the picks touch no cited callee); the 5.4.8 baseline was re-made there (`audited_at` e11d5b9ef,
`derive_purity.py` `AUDITED_AT_BY_RELEASE`), its definitions equal to beta 4's at 1b87dd185 `[C, 2026-11-27 12:0x]`.

**The proxy carries the code of both VP releases** (the MC's choice, 2026-11-27: no define, so beta 5's binaries stay
hash-identical). 0765's 5.5-only code, the replacement of VP 5.5's Lua `Exe` table (`proxy/src/proxy_lua.cpp`
`ReplaceExeTable` and its 11 C functions) and ProxyUiDraw's Lua answers (`proxy_uidraw.cpp` `LuaCanGrow`, `LuaTryGrow`,
`LuaUsage`), is inert on a 5.4.8 DLL: the 5.4.8 DLL registers no `Exe` global, `ReplaceExeTable` returns at its first
test, and the three UI-draw functions are reached only through the `Exe` C functions it would install. The reasoning
in full and the live check in the 5.4.8 take's `vpproxy.log`: release-builds.md 8.3 and 8.5. The next build for
another VP release starts there.

## 10. The public source commit of the 5.4.8 installer (D261; MC 12:3x, 2026-11-27) [L, 12:28-12:31 EST]

**Current (2026-11-27 18:2x, the re-take with 0844's fix, release-builds.md 8.6):** `x64-548-source`
acbc47bc637ac7ec2bdae808eeb6e882c03fc2a2 = parent x64-548-backport e11d5b9ef + the export of the local fix-only branch
`x64-548-shell-fix` a19254566 (main b72048d6e + 0844's f3678220f; 1,704 files: product 1,484, notes 220; export check
PASS 0 findings, also with the environment's names; differs from 6d773fcd9 in the three 0844 files only), made by the
same hand step below with `--rev a19254566`. The real installer names it. Never pushed: D307 (2026-11-28) dropped 5.4.8, and the commit was
deleted with the fork clone on 2026-11-28 (was: "LOCAL ONLY, pushed by the MC on the owner's release OK (D281)"). It can
be remade by the hand step below, as the export is deterministic for a given commit. Replaced: 6d773fcd9 (export of b72048d6e, kept locally as branch `keep/x64-548-source-b72048d`;
the TEST installer names it).

The installer's notice names one public source. c5-64bit-patch is private, so (the MC's form, beta 5's pattern) one
commit on the DLL fork holds both: `x64-548-source` was 6d773fcd94dc2d7a59b342a0b9f2bdb292bf8af7 = parent x64-548-backport
e11d5b9ef + the export of main b72048d6e's `64bit/` folder (1,703 files: product 1,483, notes 220; only `64bit/`
changed), author and committer the owner's GitHub no-reply identity (from the environment, never written to a file of
the repository). LOCAL ONLY in `C:/c5-64bit-work/9087/fork`: pushed by the MC on the owner's release OK (D281).
How: `C5_VP_RELEASE=5.4.8 C5_EXPORT_AUTHOR=<no-reply> python -I -X utf8 tools/export/package.py --rev b72048d6e
--dll-branch x64-548-backport --base Release-5.4.8 --fetch --drafts <drafts> --out C:/c5-64bit-work/9087/package`
(123 s; export check PASS 0 findings, also with the environment's names; public-text check no hit; commit 1's tree =
e11d5b9ef's tree a8343253), with a drafts folder whose `commit-1.txt` describes the 5.4.8 branch (main's describes
the 5.5 layer); then commit 2's tree (39b878f0) committed by hand onto e11d5b9ef itself with commit 2's message, date
and identity (`git commit-tree <tree> -p e11d5b9ef`), so the branch's history is the backport branch's and its DLL
commit is e11d5b9ef. TRAP: package.py always squashes the DLL branch into a new commit 1 on `--base`; a source commit
on an existing DLL commit is made by hand from its commit 2's tree as above.

## 11. Beta 7's 5.4.8 branches: `i0-548-beta7` and `x64-548-beta7` (ticket 5097 step 1, D355, 2026-12-01)

Worker impl-5097 (account B), 2026-12-01 12:17-13:xx EST, workstation. Fork clone of its own:
`C:/c5-64bit-work/5097/fork` (`git clone --shared --no-checkout` of the local fork clone, `origin` = the fork URL, `upstream`
= LoneGazebo; the tags come from `upstream`, the fork has none: `fetch origin tag Release-5.4.8` fails). Scripts and survey
outputs: `C:/c5-64bit-work/5097/scripts/`, `.../survey/`; copies in `tools/release/evidence/5097/`, whose `backports.tsv`
is the list with every commit id.

### 11.1 What "went into the 5.5 pins since beta 4" is [C, git in the clone]

Beta 4's pins are `x64-0.1b` 1b87dd185 / `i0-0.1b` f33fc46a4. The 5.5 pins since then (beta 5's x64-vp55 a2627c8ac to beta 6's
x64-vp55-defer-render-events 126d6de1a / i0-vp55 77812123a, and 0.1b6h1's 0996 heads d351d20b3 / fa720bb48) sit on
`Release-5.5`. `git cherry -v f33fc46a4 fa720bb48 Release-5.5` and the subjects: of the i0 line's 32 commits, 25 are the
0.1b pin's own commits re-picked onto 5.5 (section 2; 16 match by patch id, 9 by subject with other context), 7 are new:
0902's two (K37), 0926's (K39), 0918's Game.CanHandleActions (a feature), 0981's two CvTeam resets, 0996's (K41). The x64
line adds only the x64 layer and the features behind defines (render messages v2, deferred AI diplomacy). The upstream
fixes of 5.4.8..5.5 are in the 5.5 pins by their base; 9087's survey (section 4) chose seven of them, reused here.

### 11.2 The branches [C, L]

| Branch | Base | Head | describe |
|---|---|---|---|
| `i0-548-beta7` | `i0-0.1b` f33fc46a4 | `cfacb916ee2b35e1fa85ab43195c4ebd079aba04` | `VP64-0.1b5-15-gcfacb916ee` (the i0 line carries the tag VP64-0.1b5) |
| `x64-548-beta7` | `x64-0.1b` 1b87dd185 | `ec31af8aedd208f6195c9d3faaa8ec198c0a4cb0` | `Release-5.4.8-93-gec31af8aed` |

Pushed by URL to the fork 2026-12-01 12:35 EST as new branches (`scripts/push.sh`: refuses an existing branch name, checks
every new commit's committer is the handle and that no message has a cherry-pick line, then `git push <fork_url>`);
`git ls-remote` shows both heads above.

13 commits on each, in this order: 9087's seven upstream picks (section 3; authors RecursiveVision and JohnsterID kept),
then 0902 x2, 0926, 0981 x2, 0996 (author: the handle). Per row the i0 and x64 commits have the same patch id, and the whole
ranges too (`7bb5d9bb4a6c`, 18 files, +1036 / -68). After the seven upstream picks the trees equal 9087's
`i0-548-backport` 221353405 and `x64-548-backport` e11d5b9ef exactly (`git diff` empty), so 9087's live proof of those seven
(release-builds.md 8.5) carries. Committer of all 26: the handle (`C:/c5-64bit-work/keep/fork-author.txt`, D329); no
`(cherry picked from ...)` line (9087's branches have both a neutral committer and `-x` lines; they stay as they are).
No save-format change: the added and removed lines touch no `Serialize`, `Read`/`Write`, stream operator or save version.

How (`scripts/pick.sh`, no working tree): per commit `git -c merge.renames=false merge-tree --write-tree
--merge-base=<c>^ <head> <c>`; a clean result is committed with `git commit-tree` (the original's author, author date and
message; the handle as committer); a conflict is logged and skipped. Two-second picks, no checkout.

**The one conflict: 0926's sweep (8f588d2ea / 79e4e8100)**, 7 hunks in 5 Lua files, all context: the five files' include
lists differ between 5.4.8 and 5.5 (5.5 dropped some includes and added `CvLuaArgsHandle.h`), and in `CvLuaCity.cpp`
`lHasDiplomat` / `lHasSpy` 5.4.8 reads the index with `toValue<PlayerTypes>` where 5.5 has `luaEx_to<PlayerTypes>`.
Resolved by hand in a scratch worktree (5.4.8's lines kept, the new include and the guards added;
`scripts/commit_port.sh`, which appends a three-line port note to the message before its trailer): the commit's changed
(+/-) lines equal the original's exactly (`scripts/cmplines.sh`: 0 differing lines), its new header
`Lua/CvLuaMajorCivIndex.h` and the build-file lines included. 0996's commit then applies cleanly on top (it needs that
header's helper); without 0926's commit below it, it conflicts (`CvLuaPlayer.cpp`). All other rows: clean.

Not taken (each with why in `backports.tsv`): 0918's Game.CanHandleActions (a new Lua function; its only user is the
patch's UnitPanel.lua change, which ships only over VP 5.5's file, D330); the x64 render messages v2 (bbd106aea,
0d17c53b8) and deferred AI diplomacy (features; the 5.4.8 build lacks them, for step 2's release notes).

### 11.3 Compile checks [L]

From detached worktrees of the heads in the clone (`wt-i0`, `wt-x64`), through `quietlock.py run`:
- i0 32-bit **debug** (no LTO; 0902's `server/evidence/0902/build_x86.sh <tree> debug`): exit 0, 0 warnings, PCH 14 s,
  sources 79 s, link 2 s; DLL 26,638,336 B, SHA-256 `5a6f04def90f462109e9519a2bf87ff779056618d4d019f91c63b803ed5a86d7`.
  The release (LTO) link is the take's (D121).
- x64 **fast** with the narrowing gate (`C5_VP_RELEASE=5.4.8 tools/x64-dll/build.py --src <wt-x64> --unlocked --config fast
  --shorten --stubs C:/c5-64bit-work/keep/pins-0.1b/deps-x64-release/stubs`): exit 0, 0 errors, 0 unresolved; marker
  defines VP64_HIDDEN_EMBARK, VP64_SPEED_DANGER, VP64_SPEED_DANGER_DG7; render messages absent; compile 143 s, link 1.1 s;
  version string `"Release-5.4.8-93-gec31af8aed Clean"`; DLL 23,547,392 B, SHA-256
  `1adebbca2c29d2ba0fd28021c8455d37e943522a93e0121579a350dc3d502dae`. **Narrowing gate: 794 unique sites, baseline 808,
  0 new, 14 gone** (as 9087's e11d5b9ef: the fixes add no narrowing site).

### 11.4 Not done in step 1

No game run, no release or PGO build, no lock change: `deps/vp-5.4.8/*.lock` still name 9087's branches until step 2
re-pins them at beta 7's cut (then the 5.4.8 purity baseline at the new x64 head, `AUDITED_AT_BY_RELEASE['5.4.8']`, and the
5.4.8 model check, runbook 1.15). The picks change game results on purpose (9087's section 7), and 0926/0902/0996 change
only what a Lua call with an out-of-range index returns.

## 12. Beta 8's 5.4.8 pair: `i0-548-beta8` and `x64-548-beta8` (ticket 5381, D355 with D396, 2026-12-08)

Worker impl-5381d (account B), 2026-12-08 17:59-18:2x EST, workstation, offline (git only). Fork clone of its own:
`C:/c5-64bit-work/5381/vp548/fork` (`--shared --no-checkout` of the local fork clone, `tools/fork/fork_identity.py set`
before any commit, origin = the fork URL, tags `Release-5.4.8`/`Release-5.5`/`Release-5.5.1` from upstream
`VoxPopuliTeam/Vox-Populi`). Scripts, the table and survey copies: `tools/release/evidence/5381/vp548/` (`backports.tsv`
is the list with every commit id and every why-not).

### 12.1 What beta 7's 5.4.8 installer was built from [C, git in the clone]

Not section 11's heads. After step 1, beta 7's step 2 moved on to `x64-548-beta7b` / `i0-548-beta7b` and then
`x64-548-beta7c` / `i0-548-beta7c`: section 11's 13 commits plus, on both lines in this order, #13757 (missionaries or
inquisitors a civilization cannot have), #13732 (`City:CanBuyPlot` with no plot left, K59 b), #13747 (`GoodyHutCanResearch`
for a tech goody), "Refuse net messages whose state is missing instead of stopping" (K51, the handle), then (`-beta7c`)
"Skip culture bombs when there is no city to receive the tiles" (John Chen). The x64 DLL commit is **f865de9de**; the
fork's `x64-548-beta7c` head **25a472c8f** is the export commit on top of it (its only parent f865de9de; it changes only
`64bit/`, 1,852 files). The i0 DLL commit is `i0-548-beta7c`'s head **26ee36738**. `git diff` of `-beta7..` these two has
the same patch id on both lines (`43a0bcdd...`, 8 files +123/-66). These are the bases of section 12.2.
(`deps/vp-5.4.8/*.lock` still named 9087's `-backport` heads on 2026-12-08: the beta 7 take named its commits on its own
command lines; 12.4 moves the locks.)

### 12.2 The range and the verdicts [C]

"Since beta 7" = the 5.5 pins of 0.1b7 (`x64-vp55-0.1b7` 35ed84e90, `i0-vp55-0.1b7` 74b8a6bf1, both ancestors of
beta 8's) to beta 8's (`x64-0.1b8-pins-h1` 077dc9808, `i0-0.1b8-u2-h1` a30fb45b7): 49 i0 commits and 75 x64 commits, no
merges; the x64 extra are 28 commits of the 0562 speed packages and their `#line` renumbering (excluded); i0's two extra
are #13799 and #13680 (crash handler, i0 only on 5.5 too). None of the range is on the 5.4.8 bases by patch id
(`git cherry`). The 0.1b7h1 hotfix changed no pin (5264), and K66 (5342) and K67-K69 have no DLL part. Every DLL commit
was read (message and diff, `scripts/dump_548.sh`, `msgs.sh`) and tried alone on each base by `merge-tree`
(`survey/trymerge.tsv`).

**Taken (8), in pin order; each a crash or a game stop; all clean on both bases:**

| # | 5.5 i0 / x64 | PR | What it fixes | Reach on 5.4.8 | 5.4.8 i0 / x64 |
|---|---|---|---|---|---|
| 1 | 3493c8d8d / d56f880ae | #13728 | clear-deal-renewal net message stops the game when its players are not two different majors (K59 a) | any UI or mod Lua that sends it | f03c472de / c2847282d |
| 2 | 60262fa52 / 9e4405b4c | #13704 | religion list reallocates past 63 entries, cities read freed copies | only with more majors than the standard build; no change at 22 | e3420a1c9 / 17f7e6394 |
| 3 | 47724960c / 87e864c3e | #13692 | random civ fill erases past the end when human and AI civ lists differ | mods with an AI-only or human-only civ | 0fa24b0e8 / 60b04fb4a |
| 4 | 582e1e20f / 0e9b8ec00 | #13691 | closed major slot with no unused civ reads a NULL civ info at start | more majors than civilizations; no change at 22 | ef691fdc1 / 6364c9e32 |
| 5 | c710a6650 / 5ad00b4ea | #13688 | city-state slot without a city-state stops the game at start | CP only with No Religion and No Policies, or mods removing city-states | 9645056b7 / 452ee6b7c |
| 6 | 1e2926cfd / 98e3fa532 | #13738 | RESOURCE_PAPER looked up unchecked in the AI's diplomat purchase | mods that remove Paper | 58b66fb74 / 48e76f11a |
| 7 | e873cf49b / 1e9052b37 | #13660 | player sync vars pile up across network games in one process; the EXE's compare indexes past the list | multiplayer after a second game in one session | 6bf838357 / 117d3cdef |
| 8 | b69f7ae2c / c54ac32c6 | #13767 | a mod's AI-only major civ gets no espionage tables: stop at start | mods with an AI-only civ | e51e80c17 / df02cd6d7 |

Heads after these 8: `i0-548-beta8` e51e80c17844bf4ee4fd2e0b8155274ab9c6b3eb (`VP64-0.1b5-28-ge51e80c178`), `x64-548-beta8`
df02cd6d7a38f238f207f8e7bc03321da534b2ea (`Release-5.4.8-106-gdf02cd6d7a`); a conditional 9th follows (below). Per row i0 = x64 patch id, and the whole
ranges (`a801bde8bd50`, 8 files +51/-15, only `CvGameCoreDLL_Expansion2/`). Rows 1 and 3 have other context lines on 5.4.8 than on 5.5, so their patch ids differ from the source's; the changed (+/-) lines are equal
(`scripts/verify_548.sh`, `pid4.sh`). Author, author date and message of every commit equal the source's; committer the
handle; 0 cherry-pick lines. None of the eight files holds a `#line` directive on either base, so no renumbering (but the 9th
pick brings its own `#line`: corrected 2026-12-08, 12.5). No
save-format touch (no Serialize/Read/Write/stream operator/save version in the changed lines); #13660 changes only the
network sync archive's lifetime, #13767's espionage tables are saved by count (old saves load). Privacy
(`scripts/privacy_548.sh`, the private terms read at run time) CLEAN on both; `fork_identity.py check <clone> i0-548-beta8
x64-548-beta8` clean. TRAP met again: the `--shared` clone's one local branch is the owner's checked-out one, and a plain
`fork_identity.py check <clone>` refuses for it; check the new branches by name and push only them.

**Left out (41 DLL commits; each with why in `backports.tsv`):** speed (#13737, #13793, #13791, msw1age's two), memory
(#13522's revised form and the revert of its earlier form: not a crash fix, and the revised form conflicts; the 5.4.8 line
keeps batch 4's equal-valued earlier form 71381245e), determinism or multiplayer desync only (#13720, the tactical-zone and
trade-route UI caches, the artifact pick), AI and gameplay (#13674, #13663, #13678, #13656, #13647, #13798, #13811, #13714
and the four notque bundles #13710-#13713 with upstream's partial revert: they change game results; the two crash-looking
lines read in them are not crashes on 5.4.8: #13710's `continue` after an upgrade sits in a 5.5-only loop, #13712's
`GetWonderBuildCity` fallback is an AI choice), diagnostics (#13680; #13799 follows #13754, which the 5.4.8 line lacks),
logging and validation (#13790, #13800, #13817, #13662, #13658, #13784's DLL part), and the five H1 commits that need VP
5.5.1's data (#13668, #13648, #13702, #13818, the Worker Planner text keys).

**A 9th pick, conditional (2026-12-08 18:3x, lead-5381 #37106):** impl-5386's fix of upstream issue #13822's stop,
`acf9ac8cb` "Keep a team with a playing civ out of observer status" (author and committer the handle; made on
077dc9808 in `C:/c5-64bit-work/5386/fork`, fetched read only by `scripts/fetch5386.sh`): a civ put on the team of an unused
(observer) major slot by a World Builder map is neither major nor minor, and the first city-state quest given to it stops
the game at `CvMinorCivQuest::IsComplete`'s `UNREACHABLE` (CvMinorCivAI.cpp 1398-1399 on the 5.4.8 base, the same check;
`CvTeam::updateTeamStatus` identical on both, read in git) [C]. Picked onto both heads (`APPEND=1 pick_548.sh`), clean,
patch id ed71c2eb9416 = the source's. Heads with it: **`x64-548-beta8` 23df95f368ad127eeca0117b67d7038756ae659f**
(`Release-5.4.8-107-g23df95f368`), **`i0-548-beta8` a4287ecc936abeb7addd87df4098115129c083b7** (`VP64-0.1b5-29-ga4287ecc93`);
ranges patch id 95737fd45267 on both, 9 files +71/-17. It stays only if the MC takes #13822's fix into beta 8.
`privacy_548.sh` flags its message: the internal-id pattern `\b[1-9][0-9]{3}\b` matches the source line number in
"CvMinorCivAI.cpp:1400 in Release-5.5" (a false positive of that pattern; the 8 upstream picks are CLEAN).

### 12.3 Compile checks [L, 2026-12-08 18:47-18:52 EST, workstation, desk GAP GO 0136 #37137]

`scripts/compile_548.sh both` from detached worktrees `C:/c5-64bit-work/5381/vp548/wt-x64`, `wt-i0` (`scripts/wt_548.sh`),
each through `quietlock.py run` (below normal), on the 9-commit heads:
- x64 **fast** (`C5_VP_RELEASE=5.4.8 tools/x64-dll/build.py --src wt-x64 --unlocked --config fast --shorten --stubs
  C:/c5-64bit-work/keep/pins-0.1b/deps-x64-release/stubs`): exit 0, 0 errors, 0 unresolved; marker defines
  VP64_HIDDEN_EMBARK, VP64_SPEED_DANGER, VP64_SPEED_DANGER_DG7; render messages absent; vcvars 10 s, PCH 14 s, compile
  152 s, link 1.5 s (180 s); version `"Release-5.4.8-107-g23df95f368 Clean"`; DLL 23,551,488 B, SHA-256
  `923e75228441af8ffc83d21ce7d7b8053b19be1d1451bce25eb477bf9d7bfef3`. **Narrowing gate: 794 unique sites, baseline 809,
  0 new, 15 gone** (the same 794 as beta 7's ec31af8ae against a baseline that has grown by one 5.5 row since).
- i0 32-bit **debug** (`server/evidence/0902/build_x86.sh wt-i0 debug`): exit 0, 0 warning lines; PCH 15 s, sources 31 s,
  link 2 s; DLL 26,643,456 B, SHA-256 `62f23ad26847800657afb829a651e2a871c279b9631fc6fa891110039f10ff3a`.
Log copy: `tools/release/evidence/5381/vp548/survey/compile.txt`. These are compile checks: STEP 2 builds the shipped DLLs.

### 12.4 Push and locks [L, 2026-12-08 18:59-19:05 EST]

Pushed by `scripts/push_548.sh` on the MC's word (#37080 after the compile; #37173 took the 9th under D223 and ruled the
'1400' hit a false positive, waived in the script for exactly that line): new branches `x64-548-beta8` 23df95f368ad and
`i0-548-beta8` a4287ecc936a on the handle's fork, plain push through the clone's pre-push identity check; `ls-remote` shows
both heads (`survey/push.txt`). `deps/vp-5.4.8/dll.lock` and `i0.lock` moved to them (dated comment, Replaced lines;
x64 fingerprint v1 8c9e136e...7bc9 480 files, i0 v1 9eee3cb9...200c 476 files, `src_fingerprint.py --git`; i0 describe
`Release-5.4.8-78-ga4287ecc93` by `describe --match Release-5.4.8`). `tools/x64-dll/tests/test_vp_release.py` 18 passed.

### 12.5 Correction: the 9th pick's `#line`, and the moved heads [C; L for compile and push, 2026-12-08 19:2x-20:0x EST]

The observer-team fix adds `#line 3080` after `CvTeam::updateTeamStatus`, so that the lines after it keep their VP 5.5
numbers. On the 5.4.8 bases the line after the function (the blank line before `bool CvTeam::isMajorCiv() const`) is
**2983**, so the pushed 23df95f36 / a4287ecc9 numbered every later line of CvTeam.cpp 97 too high (`__LINE__` in asserts and
logs only; no behaviour). Found while picking the same fix onto the 5.5 pins (`scripts/h2_5381.sh` checks the number on each
base). Cause: STEP 1 skipped the #line check because no base file had a `#line`; the runbook (1.15) now says check every
pick. Fix: one commit on each line, "VP64: #line number in CvTeam.cpp after the observer-team fix" (the handle; patch id
0ebaefcc4d2c on both; `scripts/line548.sh`, `line548_msg.sh`): **`x64-548-beta8` 40f92d7b64c92b0e7f1fa7836baba1b60cae45bd**
(`Release-5.4.8-108-g40f92d7b64`, fingerprint v1 611f0907...6230 480 files), **`i0-548-beta8`
25a8607fc64f87ae8960c99c31439da70c973aa0** (`Release-5.4.8-79-g25a8607fc6`, v1 1c7f0294...d386 476 files). Compile in the
GAP of 0136 #37264: x64 fast 0 errors, narrowing 794 / baseline 809 / 0 new, DLL `c1ebb726...`; i0 debug rc 0, `e9fe7284...`.
Plain fast-forward push on the MC's word #37242 (`scripts/push_h2.sh`, `survey/push-h2.txt`); `deps/vp-5.4.8/*.lock` moved.
The same fix on the 5.5 pins (beta 8): x64 `22a12e2bc` (`x64-0.1b8-pins-h2`), i0 `f8326e6d8` (`i0-0.1b8-u2-h2`), arm
`c105cee2b` (`x64-0.1b8-u2-h2`), pushed together; there the base's number is 3080, so the fix's own line is right
(`tools/release/evidence/5381/vp548/acceptance.txt`, "BETA 8 PIN MOVE").

### 12.6 Not done yet

(Updated 2026-12-09 by impl-5381d2: the purity baseline and the model check are done, 12.7; the release builds, the
installer and the 1 h suite follow in 12.8.) Replaced: "The 5.4.8 purity baseline at the new x64 head (still e11d5b9ef),
the 5.4.8 model check, the release builds, the installer and the 1 h suite: STEP 2, from the cut." No game run in STEP 1:
the picks change nothing in a game on the shipped data except where a crash was.

### 12.7 STEP 2: the cut, the model and the base take [C; L, 2026-12-09, workstation, EXE 26577625]

- The 5.4.8 cut is **45ac7038e** = beta 8's cut main `351f7757f` (MC #37639) + one commit: `proxy/model-vp-5.4.8`
  regenerated at `x64-548-beta8` 40f92d7b6 (82 lines differ, line numbers only) and the purity baseline re-derived there
  (one row, `Player.IsMinorCivDisplayedQuestForPlayer`, re-audited as 5097 did; `AUDITED_AT_BY_RELEASE['5.4.8']` =
  40f92d7b6). Without that commit a 5.4.8 server build from main fails the purity step ("the pin drops 1 audited purity
  row(s) not in the allow-list", impl-5381r, 2026-12-09 17:14): main's model was the older 5.4.8 pin's while
  `deps/vp-5.4.8/dll.lock` already named 40f92d7b6. The commit reaches main with ticket 5381's merge (w-5381d 3658361c0).
- The 5.5.1 take moved to a newer cut (fa640f42e: the server's `kNeutral` rows for `Connection::LogError`, `LogMessage`,
  `LogWarning`). The 5.4.8 take stays on 45ac7038e on purpose (MC 0136 #37897 [C]): the table is read only for imports
  the DLL has, and the 5.4.8 x64 DLL 40f92d7b6 imports neither LogError nor LogMessage (45 of 45 covered without the
  fix), so the 5.4.8 server behaves the same with or without it.
- Base take `F:/c5-64bit-work/5381/vp548/std/run` (validated tier, `--carry pins`, survey..pack): x64 release
  230916393E858E28..., i0 CCF46B35..., `-ia` C87C9111..., VP64Server.exe FE8FE2EA...; BASE std OK 13:45:31. Full record:
  `tools/release/evidence/5381/vp548/acceptance.txt`, STEP 2.

### 12.8 STEP 2: the hotfix tier, oldexe and the installer

The 1 h hotfix tier over that base (`--base-unaccepted --require-adoption`, `--no-window`): headless stages, then
hi_journey, liveterrain (in the hotfix plan since ticket 5228; beta 7's 5097 predates it), savetest and tierreport on
c5h-new-a. The oldexe stage (release-basic, product route, EXE 4390913 on c5h-a) is not in the hotfix plan and
`take_tier.py --only` refuses a stage outside the tier's plan, so it runs in an intermediate-tier take of its own over the
same base (`F:/c5-64bit-work/5381/vp548/std/oldexe`: the light stages adopted or carried, then `--only oldexe`); it covers
the old-EXE path for both beta 8 builds (MC #37776: no VP 5.5.1 instance runs EXE 4390913). Results: below when run.

Part A (headless) [L, 2026-12-09, workstation, impl-5381d2 then impl-5381d3; work folder
`F:/c5-64bit-work/5381/vp548/std/hot`, log `C:/c5-64bit-work/5381/vp548/logs/hot.log`]:
- testdata: game copy 18:19-18:51 (1976 s), snapshot 19:56 (exit 1 = mapscript warnings only, `no GetMapScriptInfo` in
  ten DLC WB_Script files; dbbuild, compare ok), stage ok. survey, branches (carried), lock, tierraise, build (adopted
  whole, no relink, 15 s), narrowing, census, model, purity, pack: ok 19:57-19:59.
- offline ok 20:20 (rt 1164 s, hutest, scenarios, verify); suites ok 20:22 (run_suites 119 s); wholegames ok 20:41
  (the hotfix tier's one whole game, D221: tc on local1, x64 = x86, game over turn 445 Diplomatic, 463 s and 624 s).
- Waits: the take ran `--no-window`, so every heavy stage yielded to the 5.5.1 take's priority windows (COMMON 16): the
  snapshot waited 18:52-19:56 and offline's rt 19:59-20:17 (MC #37900: no override). A take beside another take that
  opens a window per stage run loses that time once per window; ask for one window gap per stage group.

Part B (game, c5h-new-a, EXE 26577625, mods548) [L, 2026-12-09, impl-5381d4; same work folder and log]:
- hi_journey 22:30-23:10 (the take's TEST installer laid by the installer, D162 journeys): stage exit 10, verdict
  failed on ONE stock-route picture; the product passed both journeys. release-basic product 515 s / stock 509 s, 6 of
  6 checkpoints the same; release-large product 21 steps, 5 of 5 checkpoints, 416 s; stock exit 3 after 14 steps,
  "checkpoint city: no usable picture: flat frame (std 0.0) (printwindow, 2 retakes)". The cause is the capture, not a
  slow city screen [C, the run's trace and pictures]: step 12's 10093 ms is the journey's own recorded wait (ok), step
  13 opened CityView in 250 ms, step 14 closed it in one poll, step 14's picture is good (std about 55), and the three
  checkpoint shots after it are PrintWindow's flat grey 84/84/84, std 0 (the failure form of human-input-testing.md
  4.7, there seen on the product route only). The stock basic game crashed 0xC0000005 without a box at its exit after
  its pass (K24, the stock route's exit crash). MC #38004: one rerun, alone, after the other items; result below.
- Option lines on this build [L, the basic product run's server.log and vpproxy.log]: `options: [Memory]
  FreeTerrainReserve = 1 (from the file)`; `terrainpool: freed before ICvGame1::Read: height 243200 + byte 243200
  blocks, 178.1 MiB` (the start-up reserve), `terrainpool: usage: the map build made height 42240/42240 + byte
  42240/42240 blocks (size/capacity), 30.9 MiB`; `extras: FixUnitPlacement: in effect (FixUnitPlacement = 1 from the
  file` and the server's `units extra FixUnitPlacement: in effect`. Both options are proxy/renderer options with no DLL
  part, so they act on the 5.4.8 build as on 5.5.1.
- liveterrain 23:10-23:13 (save REL548-TINY_0008, the stage's first 5.4.8 run): exit 1, mountain PASS (15.6 %),
  lake, hills and forest FAIL with picture 0.0 % and control 0.0 %. The server drew all four at once [C, render.log]:
  `load seq 3 change 2: live, field generation 1`, `change 3: live, field generation 2` (coast redrawn), `change 4:
  live, field generation 3`, forest 180 records. Every dump shows the city-state first-contact popup over the client
  centre: the stage's `pick` revealed 141 plots and met a city-state, the trap class of 5228's Natural Wonder popup
  (release-builds.md 20). Not a product result; carried as STOP in the tier report (MC #38017); the kit fix is ticket
  5403.
- savetest ok 23:13-23:34 (run_d10, 1260 s, headless); tierreport 23:34: GATE FAIL at hi_journey (the stock picture).
- hi_journey RERUN 2026-12-09 23:41 to 2026-12-10 00:27 [L, alone on the desk, impl-5381d4 then impl-5381d5]: D162
  verdict PASSED, both journeys on both routes (product basic 516 s, large 409 s; stock basic 516 s, large 388 s). The
  basic product journey first ended exit 5 in 140 s on the known city-screen flake (human-input-testing.md 8.5) and the
  stage's own replay passed; the basic stock game again crashed at its exit after the pass (K24). The first run's flat
  PrintWindow picture did not come back: one flat capture in two stock runs on this layout. tierreport 00:27: hi_journey
  PASS; the gate fails only at liveterrain, the kit STOP of ticket 5403 (MC #38017).

The installer [L, 2026-12-10 00:28, impl-5381d5; record acceptance.txt, release-builds.md 8.7]: owner-check D162 yes,
then `VP64-Patch-0.1b8-for-VP5.4.8.exe`, 11473847 bytes, SHA-256
fc56616617177e2bbdca71370fd8faf2f2e59993d89b201aed77863d09948db1, standard form only, source tag export/x64-bbb1e4e on
x64-548-beta8 (export commit 162fc2afc over the pin 40f92d7b6), in `F:/c5-64bit-work/5381/deliverables/0.1b8-vp548`.
publish_check offline with a local stand-in tag: 8 of 9 PASS, profile FAIL as expected (no PGO for 5.4.8).
Its notice named the handle's fork (build_installer's default `fork_url`). Rebuilt 00:35 with `--source-repo
https://github.com/VoxPopuliTeam/VP64` as the 5.5.1 installer (MC #38060; installer548.sh's SRC_REPO default):
11492792 bytes, SHA-256 5e0cfb56db13ce4e33aedc6caef04cd4a6fe01605c9153d3940ff6df984e4715, in
`F:/c5-64bit-work/5381/deliverables/0.1b8-vp548-org`; publish_check offline the same 8 of 9. This is the candidate; the
first exe (fc566166...) stays in `0.1b8-vp548` until the MC decides.

Part O (oldexe, c5h-a, EXE 4390913, mods548) [L, 2026-12-09 23:14-23:41, impl-5381d4; work folder
`F:/c5-64bit-work/5381/vp548/std/oldexe`, log `C:/c5-64bit-work/5381/vp548/logs/oldexe.log`]:
- The intermediate take's build stage adopts the x64 and 32-bit DLLs from the base but BUILDS the server, proxy,
  compositor and shell (about 9 min, through the build gates; `--require-adoption` did not stop it). The results are
  byte-equal to the base's (server fe8fe2ea90e0..., proxy 41f63bcb43cd..., x64 DLL 230916393e85...): the build is
  reproducible under the take's SOURCE_DATE_EPOCH.
- oldexe ok: release-basic, product route, installer-laid layout, exit 0, 63 steps, 6 of 6 checkpoints, 787 s
  (the same journey took 515 s on EXE 26577625). The old-EXE path of both beta 8 builds is covered by this run (MC
  #37776).
