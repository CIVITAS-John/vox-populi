# The layered rebuild, tried once: the x64 stack on upstream master 1301e9ec5 in layer order (ticket 5718)

Why: D429 makes VP64's DLL line a layered stack rebuilt on each upstream release
(`research/07-architecture-decisions/architect-2026-12-17-upstream-patch-stack-proposal.md` sections 3 step b, 6, 9,
10). The Architect named the conflict count of the layer order as the largest unknown. This is the rehearsal on
upstream's master of 2026-12-13 (`1301e9ec5`, 38 commits and 101 DLL files past `Release-5.5.1`), before the 6.0 tag.

Status 2026-12-18 02:4x EST: done. The whole stack compiles and links for x64 and x86 (debug, section 7) after two fix
rounds. **No game ran on it**, and only the full stack was compiled, not each layer's tip.

Marks: `[C]` git or source read, `[I]` inferred, `[L]` run. Every git step was offline in a clone of this ticket's own;
nothing was pushed or sent anywhere (D344, D346).

## 1. Setup [C]

| Item | Value |
|---|---|
| Clone | `C:/c5-64bit-work/5718/fork`: a plain local clone of the owner's fork clone (hard-linked objects, no alternates), push URL set to `NO-PUSH-5718`, `tools/fork/fork_identity.py set` (handle identity) |
| Base | upstream master `1301e9ec563e6e325cbd6c7212a73aa18ac753ec`, fetched with the pin `1ce8dcba5` from 5717's scratch clone |
| Input | `tools/release/series/carry.tsv` of main `27e49d641` (5717 merged on main as `50002b125`; branch `task-5717` is not on origin) |
| Layered list | `tools/release/series/evidence/5718/layered.tsv` from `scripts/layered.py`: the 172 rows in layer order (upstream, port, fix, speed, feature; history order inside a layer), the 17 fold rows left out: 155 rows |
| Driver | `scripts/replay.py`: `git cherry-pick -x` row by row in the worktree `C:/c5-64bit-work/5718/wt`; a row `branches.py` drops on this base (its diagnostic run, `branches.json`) is logged `dropped`; a conflict stops it; a resolution is a script (`scripts/res_<commit>.py`) then `--continue`, which adds an `Adapted-by:` trailer and keeps the author |
| Result | local branch `trial-5718/layered`, 80 commits, tip `9112f6f95`, tree `d866c5b5dc0d`; layer tags `trial-5718/upstream` `faacd1fa4` (12 commits), `/port` `ba9eaad03` (+13), `/fix` `c32f3a656` (+23), `/speed` `b4fd68632` (+26), `/feature` `9112f6f95` (+6); kept as `F:/c5-64bit-work/5718/trial-5718-layered.bundle` (SHA-256 `b0ec8c79...ae6d99`). (Replaced: the interim tip `d6c467c26` of 00:4x, which did not compile.) |

One order fix was needed before any pick: the port row `233b30f41` (replay history count written as 32 bits) `needs`
the fix row `95b1af909` (replay history in one block), so a pure layer order is impossible. `layered.py` places a row
whose need comes later right after that need: `233b30f41` went into the fix layer. **For the real list: move
`95b1af909` to the port layer, or `233b30f41` to fix** (a choice for the 6.0 ticket).

## 2. Counts [C]

| Layer | Rows | Picked clean | Conflict resolved | Dropped (base has it) | Left out | Merge rows | New commits |
|---|---|---|---|---|---|---|---|
| upstream | 85 | 10 | 2 | 73 | 0 | 0 | 0 |
| port | 12 (13, `233b30f41` moved out) | 8 | 2 | 0 | 1 | 1 | 3 |
| fix | 24 (+ `233b30f41`) | 21 | 2 | 2 | 0 | 0 | 0 |
| speed | 25 (+17 fold rows not replayed) | 19 | 6 | 0 | 0 | 0 | 1 fold |
| feature | 8 | 4 | 1 | 0 | 0 | 3 | 1 fold |
| all | 155 | 62 | 13 | 75 | 1 | 4 | 5 |

The 75 dropped: 56 upstream rows in `Release-5.5.1`, 16 picked upstream rows merged on master since, the revert
`8644b9894` (#13522 is on the base in its final form), and our `4df58e43b` (#13804) and `9e76bea9b` (#13740). This is
exactly 5717's drop-rule forecast (section 5.7 of `release-builds.md`). Carried: 75 picks + 5 new = 80 commits, of which
12 are open upstream pull requests (#13482 x2, #13395, #13778, #13518, #13519, #13866, #13872, #13873, #13875,
#13876, #13825/#13828), against the Architect's estimate of 65 to 85.

## 3. Every conflict and how it was resolved [C]

All 13 resolutions are scripts in `tools/release/series/evidence/5718/scripts/`; the log is `replay.log` there.

| # | Row | Layer, author | Files | Upstream cause | Resolution |
|---|---|---|---|---|---|
| 1 | `4edb1c963` #13395 defer Lua hooks | upstream, ruskyandrei | `Lua/CvLuaSupport.cpp` | #13776 `0295e0cfc` moved the file's functions into `namespace LuaSupport` and rewrote the UID system | deferred-hook block inside the namespace (definitions without the `LuaSupport::` qualifier), `DeferHook` check in `CallHook(bool&)` only, as in the row |
| 2 | `212cd1f41` #13825/#13828 window watch under Wine | upstream, Alpakinator | `CvGlobals.cpp` | #13680 `08e7e5c2c` stack-overflow handler inserts at the same three places | both kept, upstream's first |
| 3 | `1c3a9aba3` GameInfoTypes in name order | port (identity) | `Lua/CvLuaGameInfo.cpp` | #13776 rewrote GameInfo registration (ScriptingApiCollection) | **re-earned by reading**: `namedValue` still writes into the Lua table in call order (`LuaScriptingCollection::Object`), so the hash-map order problem remains; the sort rewritten into upstream's `pRegisterTypesInfo` |
| 4 | `5b2131eff` unit maintenance on each read (bug 0116) | port (identity) | `CvTreasury.cpp/.h` | #13807's third part `79755dee1` (master): the stored upkeep is written only under `CvGame::IsGameCoreUpdate()` | **LEFT OUT** by D429 point 4: upstream solves the same problem by other code; check to run on the trial build: the D24 identity test (x64 = x86) |
| 5 | `6e7a47846` the port commit | port | `CvGlobals.cpp`, `Exe/CvExeApi.cpp`, `Lua/!CvLuaApi.h` | #13754 `b6609c484` (EBP-chain stack walk on DWORD registers), #13832 `25663e348` (EXE stream readers), #13776 (64-bit-safe `luaEx_pushtag`) | `AppendStackScan` as two functions: `#if _M_X64` the port's pointer-sized scan (with upstream's two-argument `IsPrecededByCall`), `#else` upstream's (as 5381 decided: x64 keeps its own scan); upstream's readers inside the port's `#if !VP_OUT_OF_PROCESS`; upstream's `luaEx_pushtag` |
| 6 | `bc1728e75` danger lists inline | fix | `CvDangerPlots.h` | #13698 `c9418d0ee` (in 5.5.1): `CvDangerList`, keeps a heap block per list until past five | **re-earned by reading** (5381 H3 kept ours; the retained block is the problem ours solves): the row's side in all 3 hunks, upstream's field order kept; `56ba51b0a` then applied clean |
| 7 | `95b1af909` replay history in one block | fix | `CvPlayer.h` | #13776: `CvPlayer` derives from `UIDSystem::UIDObject<CvPlayerAI>`, `friend class CvPlayerAI`, constructor made private, the `TurnData` typedef moved | upstream's class head and private constructor, the row's `CvReplayTurnData` before it, the typedef changed at upstream's new place. (Corrected 02:3x: first taken as "adjacency only, both kept", which defined `TurnData` twice and made upstream's private constructor public) |
| 8 | `dc6b8ad48` hidden embarks | speed | `CvUnit.cpp` | #13559 `13e0e2ed9` appends code at the end of the file | both kept |
| 9 | `2b70ae03d` danger package | speed | `CvPlot.cpp` | #13771 `6ffb50c37`: team visibility hash around the same writes | hash lines kept around the row's `VP64_SPEED_DANGER` blocks (2 hunks) |
| 10 | `acf43168a` trade package | speed | `CvGameCoreDLLPCH.h`, `Lua/CvLuaSupport.cpp` | PCH: the row's context held the deferred-diplomacy include (feature, later); Lua: #13776 re-indented the 5 hook functions | trade include only; upstream's file with the row's `LockYield` block after each of the 5 `bHadLock` lines |
| 11 | `70392d111` P3 tactical AI | speed | `CvTacticalAI.cpp` | #13559: neighbourhood cache and placement lines at the same anchors | 4 insertion hunks, both sides kept (the row's hard-reset block after upstream's clears) |
| 12 | `b5e4cfc09` P5 path finder | speed | `CvAStar.cpp` | none: reorder only (end of file) | the row's side |
| 13 | `46c6e7ffd` open list | speed | `CvAStar.cpp` | none: reorder only (end of file) | the row's side |
| 14 | `b3932ad6c` deferred AI diplomacy | feature | `CvGameCoreDLLPCH.h` | none: reorder only (its include was before the trade package's in history) | the row's include first, as on the pin |

(Row 4 is the one row left out; 13 rows resolved, 14 entries.)

**What the layer order itself cost:** 4 of the 14 (rows 10 PCH part, 12, 13, 14) are reorder conflicts that the
history order never had: all at a shared insertion point (the PCH's package includes, the end of `CvAStar.cpp`), each
resolved in under a minute. The other 10 are upstream's code meeting ours; a plain three-way merge of the pin and
upstream master conflicts in 16 files for the same reason. The Architect's fear that "moving speed packages behind
fixes they were written after makes conflicts that never existed" proved small: no speed package depended on a fix
textually beyond those insertion points.

## 4. Silent conflicts: git merged them, x64 could not take them [C; 3 also L]

1. **#13680 on x64.** The base carries upstream's stack-overflow handler (`08e7e5c2c`), which the x64 line held since
   2026-12-08 (5381 H3: it would end the out-of-process server before the server's own route reports). A layered
   rebuild on a base that contains a held commit must turn it off actively: new port commit `4ce0f67ea`,
   `InstallStackOverflowHandler()` under `#if !defined(VP_OUT_OF_PROCESS)`.
2. **#13832 on x64.** Upstream's buffered save reader (`25663e348`, master) calls `ExeApi::CvZLibStream_*` and
   `ExeSymbols::IsResolved` from `CvGameCoreUtils.cpp`, and casts a pointer to `unsigned int` in a log line. The port
   compiles `Exe/CvExeApi.cpp` to nothing out of process, so x64 would not link. Git merged the file without a
   conflict. New port commit `b359205c7`: `AttachToSaveStream` returns false under `VP_OUT_OF_PROCESS` (reads go through
   the source as before #13832) and the hash-update call is left out. This is the 5717 `read:` item "the port against
   #13832": answered for the link, not yet for behaviour.
3. **#13810 on x64, found by the census link, not by reading.** Upstream's terrain-memory calls (`30c62b947`, master:
   `Exe::TryReleaseTerrainReserve`, `Exe::TryCompactTerrain`, called from `CvDllGame.cpp` and `CvDllContext.cpp`) had no
   answer in the port's out-of-process half of `Exe/CvExe.cpp`. New port commit `ba9eaad03`: the two and their `Can*`
   forms answer as for an unknown EXE. **Rule for every take: each new function in `Exe/CvExe.h` needs its
   out-of-process answer**; comparing that header with the answers is a one-minute check before the compile.

## 5. Checks made [C]

- **Tree against a plain merge.** `git merge-tree --write-tree --merge-base Release-5.5 1ce8dcba5 1301e9ec5` (the pin
  and upstream master, `2ec7d9cd3`, conflicts in 16 files). Outside those 16 files the trial's tree equals it except
  for `#line` lines (`CvCity.cpp`, `CvDealClasses.cpp/.h`, `CvGame.h`, `CvTacticalAI.h`, `CvUnit.h`: 0 other changed
  lines). **Its limit:** it says nothing about the 16 conflicted files, which is
  where the trial's one wrong resolution was (section 3, row 7).
- **Every pick against its source**, added after that: `scripts/audit.py` compares the changed lines of each replayed
  commit with the row's. 70 of 75 equal; the 5 others are resolutions (rows 1, 2, 3, 5, 6 of section 3), each difference
  explained there. On row 7's first form it would have shown the missing typedef line. Run it before the compile.
- **Authors.** Every other author's commit (12) keeps its author name, e-mail and date, and so did the owner's 63 when
  compared (75 of 75); after that check 28 of the owner's were given the handle as author (the trap below). Others: ruskyandrei 3, John Chen 4, JohnsterID 2, msw1age 2, Alpakinator 1. **Trap:** the clone was made
  without rule 33's `fork_identity.py set`, so the first replay committed under the owner's private identity; the branch
  was rewritten (`git filter-branch`, local, never pushed) to the handle as committer, and the owner's own replayed
  commits authored under the private identity were given the handle as author too (same person; the pre-push check
  refuses the private identity in a new commit). A real rebuild meets the same: the owner's historic fork commits
  carry the private name, so replaying them "with the author kept" would be refused by the pre-push check. Decide in
  step d: author = the handle for the owner's own commits (what this trial did).
- **`#line` fold.** The 17 fold rows are replaced by `line_check_0986.py --fix` after the speed layer on the 15 files
  the pin keeps clean (170 lines set, commit `b4fd68632`). 11 files fail the check on the pin itself
  (`CvAStar.h`, `CvCity.cpp`, `CvDiplomacyAI.cpp`, `CvGameCoreDLLPCH.h`, `CvMap.cpp`, `CvMinorCivAI.cpp`, `CvTeam.cpp`,
  `CvUnit.cpp`, `VP64SpeedPolicy.h/.inl`, `VP64SpeedVerify.h`) and were left. A feature pick (`c41c088bd`) set the
  `#line` after P3's TA14 block in `CvGame.h` back to its history value: one more fold after the feature layer
  (`9112f6f95`). So the fold runs at the end of every layer that holds package code, not once.

## 6. Time per layer [L: wall clock, 2026-12-18, one worker, offline]

| Step | Minutes |
|---|---|
| Clone, fetch, worktree, the layered list, a `branches.py` diagnostic run | about 5 |
| upstream layer (2 resolutions) | about 3 (and about 3 more for a restart to add the `Adapted-by` trailer and rerere) |
| port layer (2 resolutions, 1 left out, the #13680 guard) | about 4 |
| fix layer (2 resolutions) | about 2 |
| speed layer (6 resolutions, the fold) | about 4 |
| feature layer (1 resolution, the fold) | about 1 |
| Checks, identity rewrite, the #13832 port commit, layer tags, bundle | about 8 |
| **Replay total** | **about 0.5 h** |
| Compiles with two fix rounds | 4 (desk slot 02:28-02:32) |
| Folding the fixes into their layers, the audit, the corrections | about 15 |
| **All of step b, write-up included** | **about 1 h of work** (the Architect's estimate: 6-12 h) |

The resolutions are fast because each conflict is small; reading upstream's code to decide (rows 3, 4, 6 and the two
silent ones) is most of the time.

## 7. The compiles [L: workstation, 2026-12-18 02:28-02:32 EST, desk GAP #46751-#46760, through `quietlock.py run`]

Tree `d866c5b5dc0d` (the tip of `trial-5718/layered`), both DLLs. Debug configuration, no LTO; no release build was made.

| Round | x64 (`build.py --unlocked --config debug --census --jobs 8`) | x86 (`build_x86.sh <tree> debug`) | Cause and fix |
|---|---|---|---|
| 1 | FAILED in the PCH, 1 error | FAILED in the PCH, the same error | `CvPlayer.h`: `TurnData` defined twice. **The trial's own wrong resolution** of `95b1af909` (section 3, row 7) |
| 2 | compiles; census 340 unresolved, 2 outside the closed libraries | rc 0 | `Exe::TryReleaseTerrainReserve`, `Exe::TryCompactTerrain`: the third silent conflict (section 4) |
| 3 | rc 0, 33 s; census 338, all in the six closed libraries; linked again with the pin's stubs (`keep/pins-5.5/deps-x64-release/stubs`): rc 0, **0 unresolved** | rc 0, about 30 s | |

x64's only warning kind is `-Wdeprecated-declarations` (228 lines): no pointer truncation was reported. DLLs (deleted
with the build output): x64 with stubs `d2a2404a...`, 20,326,912 B; x86 `62b6b435...`, 19,984,384 B.

**Not verified:** any game, the D24 identity test (the check for leaving out `5b2131eff`), a release or PGO build, the
packages' verify builds, each layer's tip as a build of its own, and 5717's `read:` rows beyond those named here.

## 8. What a 6.0-tag rebuild would add [I]

- Re-run of this replay on the tag: the resolution scripts are tied to the hunks they met; on 6.0 most of the 12 open
  upstream rows should drop (if merged), and rows 1 and 2 of section 3 with them. Expect the port's conflicts to stay
  (row 5 and the three silent ones) as long as upstream keeps changing the crash handler and the save streams.
- The choice of section 1 (where `233b30f41` / `95b1af909` live) and a list rule: a row may not `need` a row of a
  later layer (`branches.py` could check it).
- Folds at the end of each layer that holds package blocks, and a decision for the 11 files the line check fails on
  the pin.
- `branches.py` cannot do this replay by itself: it stops on a port or identity conflict and skips a conflicting fix.
  A layered take needs the resolution step (scripts, or `git rerere` records carried between rebuilds; **trap:** rerere replays a wrong
  resolution as silently as a right one, as it did here with row 7's first form) and the
  identity rule of section 5.
- Steps c and d of the Architect's section 3: three builds (layer tags), PGO, identity tests per layer, D429's
  re-earn checks run (not only read), the published table.
