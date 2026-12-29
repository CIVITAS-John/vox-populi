# Upstream's open pull requests by trusted authors: what each does and whether we take it

Ticket 6011, 2026-12-23, branch `task-6011-upstream-pr-review`. Reading only: nothing built, no game run, nothing posted.
22 open pull requests of `VoxPopuliTeam/Vox-Populi`, each read whole on 2026-12-23 between 08:55 and 09:15 EST at the head named in
the table. All target `master`; all but #13901 are ready for review, none is merged. A head may move: compare it before a take.

**Marks.** `[C]` = read by this ticket in the change and in the x64 pin's source (`90095357a`). "Author:" = what the author reports from
their own test games, not repeated here. `[I]` = inferred.

**Already covered elsewhere, so not in this list:** #13866, #13872, #13873, #13875, #13876, #13885, #13914, #13915, #13917, #13918,
#13925, #13927, #13933 ([upstream-dll-takes.md](upstream-dll-takes.md), [upstream-take-13885.md](upstream-take-13885.md)), #13894, #13896,
#13828 and #13947 (own files). A search of `research/` and `tracker/` found none of the 22: every hit on one of their numbers is a line number or a count.

## 1. In short

- **Take now, 14:** #13902, #13903, #13910 (DLL part), #13912, #13920, #13921, #13923, #13924, #13931, #13932 (through the
  installer), #13936, #13937, #13938, #13939.
- **At merge, 6:** #13904, #13908, #13909, #13916, #13928 (with work of ours, section 4), #13934.
- **Leave, 2:** #13900 (stale sight counts in every existing save, section 3) and the draft #13901.
- **Saves [C]:** no pull request adds, removes or reorders a saved field, and none touches a `Serialize`, `Read` or `Write` function
  or the save version. #13900 is still not safe for existing saves, because it changes the rule behind a saved count.
- **5996's and 6004's gate [C, by a word search of the diffs; the gate itself was not run]:** none adds a message box or a process end; none touches the save
  header.
- **Multiplayer [C]:** none draws a random number and none adds game state that is written on one machine only. #13928 keeps an unsaved,
  per-machine table for the leader screens; it feeds no game state and is off in network games.
- **Crashes:** none of the 14 mends a crash. #13931 removes a false "An error in the code has occurred" box.

## 2. The table

Size = lines added / removed, files. "Applies" = `git apply --check` on the files of x64 `90095357a`. "Carried" = lines in the touched
functions that differ between `Release-5.5` and the x64 pin.

| PR, author, head | Size | What it does | Behaviour | Existing saves | Multiplayer | Our carried changes | Verdict |
|---|---|---|---|---|---|---|---|
| #13900 JohnsterID `2811e09f3c` | +213 -723, 3 | Sight and ranged attacks both follow the straight line between the two tiles' centres | Author: 2 % of ranged checks past 2 tiles open up, 1 % of tiles at sight 3 change either way | **Stale sight counts after loading, section 3 [C]** | Same on every machine, integers only [C] | None in the functions; applies | **Leave** until it recounts sight at load |
| #13901 azum4roll `ba22536f2b`, draft | +1499 -3210, 30 | One rewritten city banner script for Community Patch and Vox Populi; tooltips built on hover | Banner and tooltips look different; `City:GetBombardRange` returns a boolean second, so a script that compares it with a number breaks [C] | No effect | Interface only | Lua does not apply; one DLL line | **Leave**: draft, no description or tests, reaches players with VP's own files |
| #13902 JohnsterID `bd675feb65` | +25 -23, 1 | The "why is this spy mission disabled" text asks the spy's owner, not the city's; two checks read the obsolete tech instead of the required one | Text; the tech check matters only to mods, no CP or VP choice has an obsolete tech (author) | No effect | No effect | None; applies | **Taken** as local picks 2026-12-23 (6021, upstream-dll-takes.md 59) |
| #13903 Hokath `db875d5376` | +3 -5, 1 | The per-turn ideology check runs for AI players again. In our pin only humans reach it [C] | AI vassals follow the master's ideology; an unhappy AI may change ideology under pressure. A second author reports trying it on the save of issue #13699: it works | Layout unchanged. AI vassals with another ideology switch, with anarchy, at the first turn after loading [C] | Same on every machine | None; applies | **Taken** as local picks 2026-12-23 (6018, upstream-dll-takes.md 56) |
| #13904 JohnsterID `a0f0294ddc` | +0 -215, 25 | Removes `#if` checks that are always true and code that never compiled | None; author: preprocessed source the same in 176 of 176 files | No effect | No effect | Does not apply in 5 files (`CvDiplomacyRequests.h`, `CvGame.cpp`, `CvNotifications.cpp`, `CvPlot.h`, `CvUnit.h`) | **At merge**: no gain, many conflicts |
| #13908 JohnsterID `11005b3d29` | +0 -918, 6 | Removes 50 functions nobody calls | None. In our pin the only calls left are from other functions of the same list [C] | No effect; no field goes | No effect | `CvCity.h` conflicts | **At merge**: tidying only |
| #13909 JohnsterID `594855ae67` | +9 -1, 3 | Right reason in the vassal's independence text and for a refused peace with a city-state | Text | No effect | No effect | Two lines elsewhere in the long function; applies | **At merge**: needs a new text row; the DLL alone would show the raw key |
| #13910 JohnsterID `595506444c` | +3 -21, 2 | Purchase tooltips: supply reason once and only for units it stops; faith units name missing resources and buildings | Text | No effect | No effect | None; applies | **Taken** as local picks 2026-12-23 (6021, upstream-dll-takes.md 59) |
| #13912 JohnsterID `7af9e1f5c9` | +2 -2, 1 | A lost building's yields per improvement are taken away instead of added again | Rome's interim capital loses the Villa Food with the Palace | Food already doubled stays | Same on every machine | #13915's lines elsewhere in `processBuilding`; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13916 Hokath `4f7d4c97c7` | +13 -0, 1 | Renames the bombers' Siege promotions to Air Siege | Text (SQL only, no DLL) | No effect | No effect | None | **At merge**: comes with VP's files |
| #13920 JohnsterID `7bd7702c7f` | +4 -3, 1 | When a blockading unit dies, the cities that own the freed tiles use them at once | Better citizen placement that turn. The pin asks the city of the dead unit's own tile instead [C] | No effect | Same on every machine | The danger package's scope at the head of `CvUnit::kill`; applies | **Take now**, with a turn-time look |
| #13921 JohnsterID `26081220c7` | +2 -2, 1 | The Piazza San Marco's shorter purchase cooldown counts once, not twice | Venice waits 2 turns between civilian purchases there, not 0 | No effect | Same on every machine | None; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13923 JohnsterID `ba344276dc` | +9 -0, 2 | Sorts two lists before intersecting them, as `std::set_intersection` requires | The AI knows when a city and its capital share a sea | No effect | Same on every machine | None in the functions; applies | **Take now** |
| #13924 JohnsterID `ba2a9a1d90` | +33 -39, 1 | A Great Work goes to the closest free slot: a leftover test stopped the search once slot 0 had been offered [C] | Works land in other cities than today, for humans too | Works already placed stay | Same on every machine | None in the functions; applies | **Take now** |
| #13928 JohnsterID `d74f06f310` | +440 -398, 29 | 43-civ build: 3D leader scenes, or a picture, for leaders past the 22nd | Interface | No effect; its table is not saved [C] | Pictures only in network games | Does not apply (`CvDealAI`, `CvDiplomacyAI`, `CvDllGame`, `Exe/`, modinfo) | **At merge, with work of ours**, section 4 |
| #13931 JohnsterID `0ef1d09760` | +2 -1, 1 | World Congress proposal rights are capped at the members who can propose | No false error box with two civs left; the same players propose | No effect | Same on every machine | None; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13932 JohnsterID `9b440e8fc3` | +2 -2, 1 Lua | EUI: the Courthouse (building id 0) can be sold and hidden | Two buttons work | No effect | The usual sale message | `CityView.lua` already has our Highlight Building Bonuses edit; other lines | **Take now**, as an installer row, not a DLL commit. Done by ticket 6022 (2026-12-23), [upstream-lua-fixes.md](upstream-lua-fixes.md) 24 |
| #13934 JohnsterID `ecc149225f` | +2 -1, 1 | A mod's answer to `UnitGetSpecialExploreTarget` is no longer lost | None without a mod that listens | No effect | Same on every machine | None; applies | **At merge**: nothing in CP or VP uses it (author) |
| #13936 JohnsterID `04431aae34` | +10 -1, 1 | Units are collected before attrition, so the unit after one that dies is not skipped | That unit now takes its attrition | No effect | Same on every machine | None; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13937 JohnsterID `17777f6eb8` | +1 -1, 1 | Losing the Smithsonian Institution, West Point or Slater Mill lowers the stored bonus instead of raising it | Cities gained later no longer get the bonus of a lost building | A wrong value already stored stays | Same on every machine | As #13912; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13938 JohnsterID `fd9a77363f` | +1 -1, 1 | Retaking the capital removes the free policy buildings from the interim capital; the pin removes only real ones [C] | No second set | A second set already there stays until the capital moves again | Same on every machine | None; applies | **Taken** as local picks 2026-12-23 (6019, upstream-dll-takes.md 58) |
| #13939 JohnsterID `5707397cc3` | +2 -2, 1 | The list of tiles in sight at range 4 and 5 is no longer always empty (the pin passes a sight range of 2 [C]) | Range 4 units that need line of sight find attack tiles; author: Deity sentries step out 111 of 271 times, before 4 of 216 | No effect | Same on every machine | None in the function; applies | **Take now**, measured by itself |

Checks behind the table: all 13 DLL takes were applied one after another to the x64 pin `90095357a` without a conflict; 12 of them (all but #13910,
whose XML file was not in the trial copy) also to batch 7's candidate heads x64 `1978330079` and i0 `48b9856834`. They were not compiled.
#13920, #13923 and #13936 change line counts in files that hold `#line` blocks (`CvUnit.cpp`, `CvAStar.cpp`, `CvPlot.cpp`, `CvPlayer.cpp`), as does
#13903: the batch needs the usual `#line` commit on x64.

## 3. #13900 and existing saves [C]

1. Every tile saves, per team, how many viewers see it: `m_aiVisibilityCount` (`CvPlot.cpp` 14085 and 14101).
2. A viewer adds 1 to each tile it sees and later subtracts 1 from each, working the tiles out afresh by the sight rule both times
   (`CvPlot::changeAdjacentSight`, `changeVisibilityCount`, floor at 0, 11763).
3. #13900 changes the rule and does not recount. No code in the pin recounts sight at load: the only writes to the field are the plot's
   reset, that one function and the load itself.
4. So in a save from before the change, the first move of a viewer subtracts by the new rule what was added by the old one.
   - A tile only the old rule saw keeps its count: that team sees it for good.
   - A tile only the new rule sees can lose another viewer's count and go dark until that viewer moves.
5. The save loads and nothing in it is lost. All machines of a network game get the same wrong counts. The size was not measured; the author's figure
   is about 1 % of the tiles at sight 3. The author's "Saves: no change" is right for the layout.

**What would make it takeable:** once, at the first load of an older save, set the counts to 0 and add every viewer again. Open for that
work: how to recognise an older save without a new field, and viewers that `CvMap::updateSight` does not cover (spies' sight, `changeEspionageSight`).
#13939 does not depend on it. If upstream merges #13900 as it is, the next rebuild has the same problem for every save of the earlier version.

## 4. #13928 needs our own half

- It writes a number in the EXE's data (how many leader scenes stay loaded), found through the DLL's table of EXE addresses.
  In the out-of-process build the DLL runs in the server, where the EXE's memory is not reachable; its call then reports "unsupported" and
  players past the 22nd get the picture `[I]`: read from its own fallback, not tried with the server.
- Ticket 0381 already asks the EXE for those scenes from the proxy, switch `leader_scenes`, off by default
  ([leader-scene-player-limit.md](../02-exe-internals/leader-scene-player-limit.md) section 7). The new Lua shows a scene only if the DLL itself asked for it
  (`Game.IsLeaderSceneRequested`), so it would hide the scenes 0381 loads [C from the PR's code, not run].
- At the merge: keep the pictures, and make the DLL's answer follow the proxy's request, or leave the scenes out. It replaces #13768; never both.

## 5. Not verified

Nothing here was compiled or played. The authors' test figures are theirs. Turn times are not known for any of the takes; #13920 adds work when
a combat unit dies, #13939 when the AI places sentries and ranged units. How far AI games move from the pin's is not known; #13903, #13923, #13924 and #13939 are meant to move them.
