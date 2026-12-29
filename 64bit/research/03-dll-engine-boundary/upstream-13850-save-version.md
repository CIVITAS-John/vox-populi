# Upstream #13850 (reserved AI save fields, save version 0 -> 1) and the next VP 5.5.1 pin (D239)

Ticket 6060, account A, impl-6060, 2026-12-24 08:45-09:2x EST, branch `task-6060-save-version-13850`. Reading and git
only: no build, no game, nothing sent upstream or to the fork. Marks: `[C]` read in git (source, diff, merge-tree
simulation) on that day; `[L]` seen live (none here); `[I]` inferred, with what would confirm it.

**Read against** [C]: upstream VoxPopuliTeam/Vox-Populi master `a4f28ee0155d` (2026-12-24 16:48 +0800, #13937);
beta 10's pin batch 8 heads x64 `x64-0.1b10h-pins` `a269947cac` and i0 `i0-0.1b10h-pins` `70cce2172a` (ticket 6045);
6020's tips (6019 + 6021 + 6020 picks, from 6018's line, not on batch 8) x64 `10518849af`, i0 `cdad5daf90`; the last
released build 0.1b9h3, pins x64 `x64-0.1b9d-pins` `cd49e5a203`, i0 `i0-0.1b9d-pins` `9c47a68cc8` (ticket 5877); tags
`Release-5.4.8` `7d4dd837cf`, `Release-5.5` `3f70851088`, `Release-5.5.1` `04dec8a018`. Clone: `C:/c5-64bit-work/6060/fork`
(`server/evidence/6060/clone_6060.sh`, a `--shared` clone of 6045's clone, partial with upstream as promisor).

## 1. Result

1. **#13850 = upstream `ef1681670878a2458fd53895540e69e5ad12e4e1`** [C], a squash merge, "Reserve save fields for future
   AI overrides (#13850)", author John Chen (CIVITAS-John), committed 2026-12-23 18:33:03 -0600 = **19:33 EST**; PR head
   `db68dc263d`; parent `e42db9bcd2` (#13939). It changes **`CvGlobals::SaveVersionTags`** in `CvGlobals.h`:
   `SAVE_VERSION_LATEST = 0` becomes `SAVE_VERSION_AI_OVERRIDES = 1, SAVE_VERSION_LATEST = SAVE_VERSION_AI_OVERRIDES`.
   `CvGame::Write` writes `SAVE_VERSION_LATEST` as the first u32 of the DLL's save body, so every save of a build with
   #13850 says version 1.
2. **It adds saved fields in six `Serialize` templates** [C], each behind `visitor.isSaving() || GC.getSaveVersion() >=
   SAVE_VERSION_AI_OVERRIDES`: `CvTechAI` (`m_iNextResearch`), `CvPolicyAI` (`m_iNextPolicy`, `m_iFirstTenet`),
   `CvDiplomacyAI` (`m_aiScenarioModifier1..3[MAX_MAJOR_CIVS]`), `CvFlavorManager` (`m_bHasCustomFlavors`,
   `m_iCustomFlavorSetTurn`, `m_CustomFlavors`), `CvMilitaryAI` (`short m_aiTacticalFlavorModifier[MAX_PLAYERS * 5]`),
   `CvAIOperation` (`short m_aiTacticalFlavorModifier[5]`); `NUM_TACTICAL_FLAVOR_SLOTS` (5) in `CvDefines.h`. 14 files,
   +66 -3.
3. **Nothing reads the new fields** [C, `git grep` on upstream master `a4f28ee01`]: each is only initialised, reset and
   serialised. #13850 changes the save layout and no behaviour (its PR text says the same: groundwork for "VD" AI
   overrides that later changes gate behind their own flags).
4. **An older build does not refuse a version 1 save; it misreads it** [C reading; effect I]. `CvGame::Read` at both
   batch 8 heads, at 0.1b9h3's pins and on upstream master reads the version into `GC.setSaveVersion` and never compares
   it with `SAVE_VERSION_LATEST`; the hash check after it only logs. A build without #13850 reading a version 1 save stops
   reading `CvTechAI` (the first of the six in the player's data [I: order not traced]) before its new field and reads
   every later value from the wrong place: a crash, a failed sentinel or a silently wrong game. Not run.
   The newer build loads a version 0 save with neutral defaults [C]. Our server's own save reader skips the version
   (`srv_remote_savevariant.cpp`, fixed offset `0x14`), so nothing of ours notices it [C].
5. **The first raise ever** [C]: `SAVE_VERSION_LATEST = 0` at `Release-5.4.8`, `Release-5.5`, `Release-5.5.1`, both
   batch 8 heads and 0.1b9h3's pins. Our test host's synthetic save body also writes 0 (`proxy/tools/hutest/hutest_host.cpp`
   `HtSaveBody`); it must follow if a pin ever takes version 1.
6. **No later upstream commit depends on #13850** [C, section 2]. Each of the eight DLL commits merged after it, and the
   three merged just before it, names none of its identifiers in its changed or context lines, and a simulated pick
   (`git merge-tree`) gives the same result with and without #13850 under it on all four heads. #13850 itself picks
   cleanly onto all four heads.
7. **Recommendation** (section 4): route B, take the later commits and leave #13850 out of every VP 5.5.1 pin, with the
   guard of section 5 in the pin-batch tools; #13850 comes in with the VP 6.0 rebuild (D429), whose base already breaks
   5.5.1 saves for other reasons (#13736, #13781: `upstream-dll-takes.md` 27.5). Cost today: one left-out commit, no
   conflict, no lost fix. The owner decides only if a later upstream fix or feature that VP64 wants turns out to need
   #13850's fields.

## 2. The later commits and whether they need #13850 [C]

Script `server/evidence/6060/deps_6060.sh`, output `deps.log` (2026-12-24 08:5x EST). Every first-parent commit of
upstream master from #13946 to `a4f28ee01`; "pick" = `git merge-tree --write-tree --merge-base X^ <head> X`; "with
#13850" = the same onto a scratch commit (head + #13850, `commit-tree`, no ref); "on pin" = an equal `patch-id
--stable` among the head's own commits. "b8" = batch 8 heads, "6020" = 6020's tips.

| Upstream | Merge commit | When (EST) | Needs #13850 | On pin already | Pick onto b8 x64 / i0 (with or without #13850, same) |
|---|---|---|---|---|---|
| #13946 tactical BFS distances, post-combat radius (1e00) | `4e8ceeff6b` | 12-23 19:23 | no (before it; no shared file) | no | **CONFLICT `CvTacticalAI.cpp`** on all four heads, with and without #13850 |
| #13899 remove unused tactical AI and path functions (JohnsterID) | `800e8a1022` | 12-23 19:29 | no (before it; shares `CvMilitaryAI.cpp/.h`, other lines) | no | clean / clean |
| #13939 sight at range 4 and 5 (JohnsterID) | `e42db9bcd2` | 12-23 19:31 | no (before it) | 6020's tips (`aefd154f47`, `cdad5daf90`); not b8 | clean / clean |
| **#13850** | `ef16816708` | 12-23 19:33 | - | no | clean / clean |
| #13944 skip unused reachability indexes (1e00) | `c636fc355f` | 12-23 20:54 | **no** (no identifier, no shared file) | no | **CONFLICT `CvDangerPlots.cpp`** on x64 (b8 and 6020), clean on i0; same with #13850 |
| #13914 religions sorted by a strict order | `f0d018fa16` | 12-23 21:44 | no | yes, b8 (`63445ae2b7`, `06afe4d3aa`) | clean (no change) |
| #13915 Great Work yields kept up to date | `ed1d422c5f` | 12-23 21:46 | no | yes, b8 (`312df11c67`, `461a7ac0b4`) | clean (no change) |
| #13912 lost building's yields from improvements | `956909058b` | 12-23 21:48 | no | yes (6019) | clean (no change) |
| #13924 closest free Great Work slot | `0fe1e077ce` | 12-23 21:50 | no | 6020's tips only (`4f0b98fd3e`, `324d6dbe9e`) | clean / clean |
| #13921 purchase cooldown reduction once | `055ece5909` | 12-23 22:18 | no | yes (6019) | clean (no change) |
| #13951 forecast tactical sight after embarking or landing (John Chen) | `63e831a5ee` | 12-24 02:25 | no | no | clean / clean |
| #13937 lost building's gold conversion | `a4f28ee015` | 12-24 03:48 | no | yes (6019) | clean (no change) |

Before #13946 and after batch 8's cut: #13931 (`4f46989f52`, on b8 by 6019), #13919, #13911, #13886 and the
2026-12-22 merges of CIVITAS-John's tactical pull requests were not swept: they are older than #13850 and cannot depend
on it. The two conflicts (#13946, #13944) are with our pins' own tactical code, not with #13850 [C: same conflict without
it, and #13850 touches neither file]; they belong to whichever ticket takes those two. #13944 probably builds on #13946
(same author, same files) [I: not simulated in order].

6020's picks (#13923, #13924, #13920, #13939) and 6019's and 6021's: all are PR heads picked before the merges; none
touches a file of #13850 (`upstream-dll-takes.md` 58-60 list no saved field) [C].

## 3. Why this is a pin matter and not a beta 10 matter [C]

Beta 10's pin (batch 8, `a03bcab62` on main) has neither #13850 nor any later commit of the table but those it already
picked from PR heads. D239: builds of one VP version load each other's saves. A VP 5.5.1 pin that takes #13850 writes
version 1 saves that 0.1b9h3, beta 10 and every earlier VP 5.5.1 build misread (1.4). The existing pin-batch arm "saves
both ways with the released DLL" (6019, 6020, 6045) would most likely show that as a failed load of the new save in the
old build [I], but only after both lines are built and a game is played, hours after the pick.

## 4. The three routes, and what each costs [C for the git facts, I for the cost in hours]

**Route A, stop layer 1 at the commit before #13850** (take upstream only up to `e42db9bcd2`). VP64's layer 1 is a set
of picks on `Release-5.5`, not a range of master, so the cut means: no upstream commit merged after 2026-12-23 19:33 EST
until the next VP release. Left behind today: #13944 (speed), #13951 (tactical sight) and #13924 in its merged form
(6020 already has it from the PR head). Five of the eight later commits are already on the pin from PR heads, so the
loss today is small, but it grows with every upstream merge and it blocks bug fixes that D44 takes without asking.
Conflicts: none added. 43-civ line: the same cut. Owner's decision: none needed now; at each later fix, "wait for 6.0".
Verdict: equal to B today, worse than B from the next upstream fix on.

**Route B, take #13850's later commits without it** (recommended). Every later commit applies with the same result
without #13850 (section 2). Cost: one row "left out until the VP 6.0 rebuild: save version (D239), ticket 6060" in the
batch's record (the decisions folder or carry.tsv notes, as the batch's ticket chooses), and the guard of section 5 at each
batch. Conflicts: none from #13850 (the two of #13946 and #13944 are there in every route). Future cost: an upstream change
that uses the reserved fields (the overrides themselves) needs #13850 and is then either left out too or taken by
reading, without the saved part only if the value need not survive a save; that is when the owner decides (D239 against
the feature). 43-civ line: the same commits; the arrays are sized by `MAX_MAJOR_CIVS` and `MAX_PLAYERS` of that build,
nothing more [C]. 5.4.8 line: not touched; its hotfixes take crash fixes only and none of these is one (D355, D410) [C:
`SAVE_VERSION_LATEST = 0` at `Release-5.4.8`].

**Route C, the next pin as a save break, shipped only with a VP version change.** Under D239 and D407/D410 (majors on
VP 5.5.1 only) this means: #13850 waits for the VP 6.0 rebuild (D429), where the new base brings it with no pick at all.
Taking it into a VP 5.5.1 pin instead would break the save promise inside one VP version: players' version 1 saves
misread by any earlier VP64 5.5.1 build and by stock 5.5.1 (1.4); the owner's decision, with a player note and the
installer's version check. Gain from taking it on 5.5.1: nothing for players (no behaviour, 1.3). Extra cost if ever
taken: `hutest_host.cpp`'s synthetic body (1.5), the D24 and "both ways" arms against older builds turn red by design,
and multiplayer pairs must not mix (D398: same patch anyway).

**Not recommended either, route D, #13850 without its saved part** (the fields in memory, no `Serialize` lines, version
kept 0). It would let a later change that uses the fields apply cleanly, but such a change would then lose its value at
every save and load: a load would not continue the running game, which is what `save-determinism.md` exists to
prevent. Only as a reading choice per later change, not as a standing row.

**DECIDED 2026-12-24 by the MC (D44, D239): route B.** #13850 is left out of every VP 5.5.1 pin.

**So**: B now (nothing to decide), C at VP 6.0 (already the plan, D429). The owner decides only if (a) a later upstream
change that VP64 wants needs #13850's fields, or (b) the MC wants a VP 5.5.1 build that writes version 1.

## 5. The check that catches a save-version raise in any future pin: draft ticket for the MC to file

Prototype (git only, not the tool; prints commits without their author, since the scratch commits of `deps_6060.sh` carried the local git user's name until it was set to the handle after the run, 2026-12-24): `server/evidence/6060/save_guard_6060.sh <clone> <released> <candidate>`, output
`save_guard.log` [C, 2026-12-24 09:0x EST]. Arms: 0.1b9h3's pins against batch 8 heads x64 and i0, and against 6020's x64
tip: PASS, with 6 (x64) and 5 (i0) commits listed to read, all our own or picked save-neutral changes already reviewed
under D239 (known-players table length, save writes in blocks, danger plots, unit supply, city connections); batch 8
heads + #13850 (scratch commits `0024a99f1a`, `7b848edf98`): FAIL twice each (the version line, and #13850's patch id).

> **Title**: Pin-batch tools: a save-format guard (save version, known save-breaking upstream commits, save-stream lines
> to read) against the last released pins (from 6060)
> **Touches**: `tools/release/stages/dllgate.py` (a new row kind) and `tools/release/series/dllgate-listed.tsv`
> (its rows), `tools/release/tests/` (or the series tests beside `test_dllgate_header.py`), `research/06-tooling-and-workflows/
> runbook.md` (the command), the ticket's file. Layer: none (tooling, not a DLL commit); it guards layer 1 picks.
> **Acceptance**: (1) a `value` row kind in `dllgate-listed.tsv`: `CvGlobals` `SAVE_VERSION_LATEST` resolves (through
> the enum, as `SAVE_VERSION_AI_OVERRIDES = 1` must count as 1) to the listed value, 0 today; another value FAILs (exit 11)
> with "save version raised: saves will not load in the released builds (D239); the owner's decision". (2) a `breaks`
> row kind listing upstream merge commits known to break VP 5.5.1 saves (#13736 `62d05b2d6`, #13781 `5dadb5c69`, #13850
> `ef1681670`): a tree that holds one by ancestry or by equal patch id FAILs; `layered.py` and `reearn.py` run it as they
> run dllgate now, so every pin batch and every rebuild meets it. (3) `--since <released commit>` lists, without failing,
> each new commit whose changed DLL lines touch the save stream (`visitor(`, `MOD_SERIALIZE`, `kStream <<`/`>>`,
> `SaveVersion`), for the batch's "Save format (D239)" paragraph. (4) hermetic tests: a tree with version 1 fails, one with
> `SAVE_VERSION_LATEST = SAVE_VERSION_X` where X = 0 passes, #13850's patch on top of batch 8 fails (as `save_guard.log`),
> batch 8 passes. (5) the row changes only with a VP version change or the owner's decision, said in the tsv's header.
> Not covered by a text check, and still the D24 "both ways" arm's job: data rows of the database inserted mid-list
> (#13736's kind), a width change without a version raise (#13781's kind), a field added outside a version guard.
> **Size**: 3 h. **Needs**: none (text only). **After**: beta 10's cut (the pin-batch tools are frozen until then).

The runtime arm stays as it is and gains one sentence in the pin-batch acceptance: the save written by the candidate is
loaded by the LAST RELEASED build (today 0.1b9h3, `3a027f87`), not only by the base; 6019's, 6020's and 6045's "both
ways" already do this [C: 58.2, 60.4].

## 6. Not verified

- The effect of a version 1 save in an older build (1.4) was not run: no build was asked for. A D24 or "both ways" arm on
  batch 8 + #13850 would show it (two builds, about 1 h with a place).
- The order of the six objects in the save (which is misread first) was not traced.
- #13944 after #13946 in their own order onto the x64 head was not simulated; the conflicts were not looked into.
- The prototype guard's line pattern is a reading aid: it would miss a save change written with another stream name.
- Upstream commits after `a4f28ee01` (2026-12-24 03:48 EST) are not covered; the guard of section 5 is what covers them.
