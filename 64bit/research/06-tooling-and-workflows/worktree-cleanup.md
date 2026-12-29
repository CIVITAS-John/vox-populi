# Removing agent worktrees whose work is on main

How to clean `.claude/worktrees` of the main checkout without losing work: the rules, the proof, the tool, and what
each pass removed. Ticket 5418 (2026-12-10). The commands are also in [runbook.md](runbook.md) section 6.6.

## 1. Why the simple tests are not enough `[L]` 2026-12-10

- Most agent branches reach main as a **squash** (one commit made by the MC from the branch), so the branch's own
  commits are never ancestors of main: `git branch --merged main`, `git merge-base --is-ancestor` and "commits on no
  remote" all call such a branch unmerged. The MC's pass of 2026-12-10 (removed 107, C: free 48.7 -> 112.2 GB) skipped
  189 worktrees for "unpushed commits" for this reason.
- Commit patch-ids do not help either: a squash's patch is the sum of the branch's commits, and the MC often resolves
  tracker and README conflicts in the squash, so no single patch-id matches.
- `git worktree remove` (without `--force`) refuses a worktree with any untracked file. The implementers' empty
  `.implementer-worktree` marker is untracked (not in `.gitignore`), so it blocks every implementer worktree; ignored
  build output is deleted without a question (runbook 6.6: size it first).

## 2. The proof used (per path, not per commit)

For a worktree whose HEAD has commits main lacks: take the merge base with main and every path the branch changed
since it (`git diff --name-only --no-renames <mb> HEAD`). A path is proven when

- **exact**: main's history since the merge base (`git log -m --raw <mb>..main -- <paths>`, merges diffed against each
  parent) has the path at the branch's blob, or main's tree has it now; for a path the branch deleted, main deleted it
  too or lacks it now. Later changes on main do not matter: the branch's content reached main once.
- **lines**: otherwise, every added line of the branch's diff for that path is in main's current file, and no removed
  line of 12 or more characters is still in it (covers squashes whose tracker or README conflicts the MC resolved).

A worktree is removed only when every path is proven and none of these holds: locked; local changes (`git status
--porcelain` other than an empty `.implementer-worktree`, which is deleted first); a protected or live name; any file
under the folder (full walk, ignored output included) or its git admin files (`HEAD`, `index`, `logs/HEAD`) newer
than 2 h, or 24 h when a ticket the branch names (`task-NNNN-...` or a commit subject starting with `NNNN`) is not
done on main. The tool re-checks HEAD, status and age right before `git worktree remove <path>`, never `--force`, and
keeps the branches.

## 3. The tool

`research/06-tooling-and-workflows/evidence/5418/wt_prove.py` (standard library; sets its own priority to below
normal, its git children inherit it). Read-only unless `--remove`:

```
python -I -X utf8 research/06-tooling-and-workflows/evidence/5418/wt_prove.py --repo <main checkout> \
  --out C:/c5-64bit-work/<t>/dry.json --skip-name <own agent id> [--skip-name <live agent id>] \
  [--protect <folder name>] [--idle-h 2] [--open-ticket-idle-h 24]          # dry run: action would-remove / keep
... same arguments ... --from-dry C:/c5-64bit-work/<t>/dry.json --remove    # removes the dry run's would-remove rows
```

`--from-dry` takes a dry run's would-remove rows as proven while the worktree's HEAD is unchanged (main only grows, so
the proof holds) and proves nothing again; lock, status, age (full walk) and the admin files are checked again, and the
removal is skipped when HEAD or status changed. Without `--from-dry`, `--remove` proves and removes in one pass. Run
the removal through `perf/quietlock/quietlock.py run` (no `--take`) after a plain GAP on desk 0136 (runbook 6.1a).

The JSON has one row per worktree: action, reason, unmerged commit count, per-path proof counts and the unproven paths
with the first missing line, tickets named and their state, newest file time, size.

## 4. Passes

### 4.1 MC, 2026-12-10 (before 5418)

Removed 107 worktrees (C: free 48.7 -> 112.2 GB); skipped 278: 189 "unpushed commits", 24 local changes, 31 ticket not
done, 24 modified in the last 2 h, 5 locked, 4 protected names (`agent-a2cb4ccc778a2f673`, `agent-a7d60f9de42310d14`,
`epic-1200-ipc-transport-32a9c4`, `oneoff-9081-installer-customizations-a02082`; kept protected by 5418 too).

### 4.2 Ticket 5418, 2026-12-10 `[L]`

Before: 329 entries in `git worktree list`, 295 folders under `.claude/worktrees` (some entries are elsewhere).

Dry runs over the 291-294 worktrees under `.claude/worktrees` (each about 25 min at below-normal priority; the time is
the path-limited `git log -m` per worktree and the full walk of the removable folders):

| run | proofs | would remove | kept: not proven | local changes | modified (2 h / 24 h open ticket) | locked | protected or own |
|---|---|---|---|---|---|---|---|
| dry 1 (19:46, main be1fbbf05) | exact, lines (main's current file only) | 108 (36.8 GB) | 125 | 28 | 1 / 14 | 9 | 6 |
| dry 2 (20:12, main 3b85d5d7d) | + moved, lines over every main version since the merge base, squashed | 147 (50.0 GB, 4.13 M files) | 84 | 27 | 2 / 17 | 11 | 6 |

Of dry 2's 147: 141 had commits main lacks (6 were plain ancestors of main), 84 needed the lines proof for at least one
path, 18 were proven only as a whole take (squashed), 82 carried the empty marker, 21 named a ticket that is not done
(epic leads of 0042 and 0562, 5115, 5123, 5180, 5229, 0673) and had been idle for over 24 h.

The 84 kept as not proven are listed in [evidence/5418/kept-unproven.tsv](evidence/5418/kept-unproven.tsv) (ticket
and state, unmerged commits, the paths not proven): by their unproven paths, 16 touch code, 57 notes (research,
docs, Markdown) and 11 evidence only. Typical causes: evidence and scratch files the MC did not take, logs scrubbed of
private paths or e-mail addresses before the merge, hand-over notes (`STATE-*.md`) written after the squash, and
README rows the MC reworded. They need a person (or the MC) to say the rest is not wanted; no tool proof exists.

The removal pass (20:42-21:33, 51 min, `--from-dry` dry 2, through `quietlock.py run` after `GAP START 5418` on desk
0136 #39558, END #39646): **147 removed, 0 failed, 0 changed during the run**, 50.0 GB in 4.13 M files by the walk;
C: free 86 -> 125 GB by `df` (other work wrote to C: during the hour, so the drive gained less than the sum). About
3 worktrees a minute: the time is the full walk (age and size) and Windows deleting the files. List with proof kind and
size: [evidence/5418/removed.tsv](evidence/5418/removed.tsv). Branches kept (no `git branch -d`).

After: 193 entries in `git worktree list` (336 when the removal started: 7 new worktrees appeared during the dry runs
and 4 during the removal), 159 folders under `.claude/worktrees`, none prunable.

### 4.2a MC, 2026-12-17 23:57 to 2026-12-18 00:50 EST `[L]`

Cause found by MC-B (#46675) after the Lightbearer saw C: fall about 7.5 GiB/h (#46672): 403 `agent-*` worktrees, about 0.45 GB each before any build (71 made on 2026-12-17, 27 after 20:00). Pass: plain `git worktree remove <path>` (no `--force`) on every `agent-*` worktree whose newest of the gitdir's HEAD, index and logs/HEAD and the folder itself was over 6 h old; branches were kept, so nothing committed is lost, and git itself refuses any worktree with local changes or untracked files. Result: 199 removed, 169 refused (local changes or untracked files: the empty `.implementer-worktree` marker counts), 5 locked, 31 used in the last 6 h. C: free 97.2 GB to 174.3 GB (77 GB). The 169 refused need the 5418 proof tool (section 3) or a look each. Branch refs of the removed ones stay until a branch clean-up.

### 4.3 What the next pass should know

- Run the dry run first and read its keep reasons; then remove from it with `--from-dry` (the proofs are not redone).
- The 84 not proven need the MC: either merge what is missing, or record that it is not wanted, then remove them by
  hand with `git worktree remove` (an untracked file makes it refuse; never `--force` on work nobody has looked at).
- The 27 with local changes are mostly empty-marker plus an untracked scratch folder (`scratch-*/`, `.scratch*/`,
  evidence not committed) or a finished lead's uncommitted MC-STATE edits: the same judgement applies.
- Rows kept only for the 24 h open-ticket rule (17 in dry 2) become removable a day later if still idle.

### 4.4 Ticket 5769 step 1, 2026-12-18 15:02-16:06 EST, read only `[L]`

Nothing was removed. 263 folders under `.claude/worktrees`, 92.6 GB (main 23629907b). One row a folder, with branch,
tickets and states, proof, idle hours, size and reason: [worktrees.tsv](../../server/evidence/5769/worktrees.tsv).

| group | folders | GB | what it means |
|---|---|---|---|
| removable-a | 2 | 0.7 | clean, every commit on origin or main |
| removable-b | 55 | 19.8 | clean, commits on no remote, content proven on main per path (section 2); the local branch stays |
| decision: not proven | 27 | 9.0 | clean, ticket done or withdrawn, paths in [unproven.tsv](../../server/evidence/5769/unproven.tsv); every commit stays on its local branch |
| decision: stale | 11 | 3.2 | shows 1 to 1496 staged changes but holds no work: its branch moved on from another folder, index and files equal an older commit of that branch |
| decision: own files | 13 | 4.1 | changed or untracked files whose content is nowhere else |
| decision: files on main or a branch | 3 | 0.7 | changed or untracked files whose content main or a branch has |
| decision: other | 2 | 0.0 | leftovers git does not know: an empty folder and one with only a `.git` file |
| keep | 150 | 55.0 | changed in the last 24 h (or 3 days), ticket not done, protected name, ticket or epic, locked, in use, not `agent-*` |

- **Of the 13 with own files, two hold code that main lacks:** `agent-ac4419edfc520898a` (5429, `tools/mp/pair/flow.py`:
  `LogMark` sees a log that was made again and is already longer) and `agent-af6c22c7864afc809` (5234,
  `shell/composite/unit_filter.cpp`: a diagnostic count of bad bone rows). The rest is scratch: briefs, logs, polling
  scripts, a 12 MB desk dump, an older `tools/netshape/profile.py` (main has `ns_profile.py`), other versions of 5303's
  and 5454's evidence.
- **Ignored files:** 0.45 GB in all 263 folders, interpreter and build output; no save, live log, picture, bundle or
  `.profdata` in any `agent-*` folder. No junction or symlink in any folder, no file hidden from `git status`.
- **13 of the kept (4.7 GB) are kept only because their done or withdrawn ticket belongs to epic 0042 or 0686,** which
  the MC protects as a whole; the tool proves all 13.
- **Where the tool and the ticket's acceptance differ.** The acceptance asks for commits on origin or main: only 2
  folders pass. The tool proves content per path, because branches reach main as squashes: 55 more. The tool also does not
  look at: processes that use a folder, links, ignored files, files hidden from `git status`, the queue's ticket states
  (it reads the tracker file only), commits that only the folder's own HEAD history names, pushed but unproven branches.
  `server/evidence/5769/wt_survey.py` and `wt_changes.py` do, and `wt_list.py` joins all of it.
- **Two traps.** (1) `wt_prove.py` ends with WinError 206 on a branch with a very long path list (above 32,767
  characters on one command line) and writes nothing, after 15 minutes of work; `server/evidence/5769/wt_dry.py` runs it
  unchanged with such calls cut up and keeps finished proofs. (2) `git status` rewrites a worktree's index, which makes
  it look used: set `GIT_OPTIONAL_LOCKS=0` for every look.
- Times: survey 16 min (263 folders, below normal priority), dry run 23 min, rehearsal of step 2 under 2 min.

The command of step 2, from the main checkout (the result is in 4.5):

```
export GIT_OPTIONAL_LOCKS=0
python -I -X utf8 server/evidence/5769/wt_survey.py --repo <main checkout> --out C:/c5-64bit-work/5769/again.json   # processes, 16 min; optional
python -I -X utf8 research/06-tooling-and-workflows/evidence/5418/wt_prove.py --repo <main checkout> \
  --out C:/c5-64bit-work/5769/removed.json --idle-h 24 --open-ticket-idle-h 24 \
  --from-dry server/evidence/5769/step2.json --remove
```

`step2.json` holds only the 57 removable rows with their HEADs; the tool skips every other folder and any of the 57 whose
HEAD, status or age changed. All 57 carry the implementers' empty `.implementer-worktree` file, which the tool deletes
first, since plain `git worktree remove` refuses an untracked file. The same command without `--remove` named the same 57 at
16:05. `git worktree prune --dry-run -v` named nothing.

### 4.5 Ticket 5769 step 2, run by the MC, 2026-12-18 16:21 EST `[L]`

The command above on the 57: **57 removed, 0 failed, 208 kept**, 20.5 GB by the tool's record
(`C:/c5-64bit-work/5769/removed.json`, main 56ebb2039); the 57 names are exactly those of `step2.json`. Then `git worktree
prune`. C: free afterwards: 135 GB (MC #48312); 130 GB at 15:02, with other work writing to C: in between. The branches stay.

### 4.6 Second list, open (the 56 that need a decision, state of 2026-12-18 15:19)

Nothing here goes without the MC's yes. Names and reasons are the `decision` rows of
[worktrees.tsv](../../server/evidence/5769/worktrees.tsv).

| group | folders | GB | after a yes | look first? |
|---|---|---|---|---|
| 2a not proven on main | 27 | 9.0 | **the same command**, with `--from-dry server/evidence/5769/second-list-2a.json` | no: clean folders, every commit stays on its local branch. It waives the ticket's rule "no unpushed commits"; pushing the branches first would keep it |
| 2b stale | 11 | 3.2 | not by this command: the tool and plain `git worktree remove` both refuse staged changes. The MC names the way (bring the folder to its branch's state first, or an exception to "never `--force`") | no: index and files equal a commit of the folder's own branch |
| 2c own files | 13 | 4.1 | not by this command | **yes**, see below |
| 2d files on main or a branch | 3 | 0.7 | not by this command: the changed files have to go first | no: the same content is in a commit |
| 2d leftovers git does not know | 2 | 0.0 | not by this command: they are not worktrees (one is empty, one holds a lone `.git` file) | no |

`second-list-2a.json` carries the 27 with their HEADs as the tool's `would-remove` rows. They are **not** proven: there the
MC's yes stands in the place of the proof. The tool still checks lock, status, HEAD and age. This list was not rehearsed.

Of 2c's 13:

- **Kept until their owners are asked (MC #48312):** `agent-ac4419edfc520898a` (5429, `LogMark` in
  `tools/mp/pair/flow.py`) and `agent-af6c22c7864afc809` (5234, the diagnostic in `shell/composite/unit_filter.cpp`).
  Main has neither change.
- **Somebody looks first, 11:** scratch, logs and briefs in `agent-a17e0fc5a1ad15b99` (5509), `agent-a5aef307be12fcc68`
  (5162), `agent-a61a41d37c286f300` (0562), `agent-ab999b9013953fd95` (5270), `agent-ae504137493778054` (5469),
  `agent-adeadf3fa6266fa60` (5231); other versions of evidence that main has in `agent-aad19b3284e2e7e04` (5303) and
  `agent-af10bb0c0ff0b0367` (5454); a small change in `agent-a339b62dcf4c50ed7` (3704, one line marked as a local build
  fix) and `agent-aac47e69daa375d63` (0681, one line of `arm2.sh`); `agent-a3c7a7b585bd7a6e7` (5427, `profile.py`; main
  has `ns_profile.py`). By name, size and, for the changed files, the diff, nothing here looks worth keeping `[I]`; the
  scratch files were not read one by one.

## 5. DECIDED: how the number stays small (MC #48312, 2026-12-18)

Of the folders that existed on 2026-12-18 at 16:00, 39 were made on 2026-12-17 and 55 that day, about 0.37 GB each: up to
20 GB a day.

1. **The worker, at hand-back,** names its worktree folder (`agent-...`) in the hand-back and leaves nothing uncommitted in
   it: what matters is committed, scratch belongs in `C:/c5-64bit-work/<ticket>/`. Check: `git status --short` shows at most
   `.implementer-worktree`.
2. **The MC, once a day,** runs this pass on the folders idle for 24 h whose ticket is done. From the main checkout, with one
   `--skip-name` for each running or parked agent of both accounts:

```
export GIT_OPTIONAL_LOCKS=0
mkdir -p C:/c5-64bit-work/worktrees
ARGS="--repo . --idle-h 24 --open-ticket-idle-h 100000 --protect worker-desk --protect epic-1200-ipc-transport-32a9c4 --protect lead5393-11 --protect oneoff-9001-tracker-page-5e20a7 --protect oneoff-9081-installer-customizations-a02082 --protect oneoff-9082-beta-known-issues-79179a --skip-name <agent id> --skip-name <agent id>"
python -I -X utf8 server/evidence/5769/wt_dry.py $ARGS --out C:/c5-64bit-work/worktrees/dry.json
# read the would-remove rows, then
python -I -X utf8 research/06-tooling-and-workflows/evidence/5418/wt_prove.py $ARGS --out C:/c5-64bit-work/worktrees/removed.json --from-dry C:/c5-64bit-work/worktrees/dry.json --remove
git worktree prune
```

- **`--open-ticket-idle-h 100000` is what makes "whose ticket is done" hold.** With 24 the tool also takes a folder whose
  ticket is open once it is idle for a day: in 5769's dry run 17 such folders were `would-remove` (5769's own list had taken
  them out). With 100000 (11 years) an open ticket's folder always counts as used `[C]` (impl-5769, read in `wt_prove.py`).
  The tool counts only `done` and `closed` in the tracker file as done; a `dropped` ticket's folder stays.
- The tool does not see a process that uses a folder: the `--skip-name` list has to be complete.
- Run as a whole in this form: not yet. The dry run took 23 min for 263 folders.

3. Not decided, offered with the proposal: `.implementer-worktree` in `.gitignore`, so that plain `git worktree remove`
   works on a clean folder; `wt_dry.py`'s cutting of long calls moved into `wt_prove.py`.
