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

### 4.3 What the next pass should know

- Run the dry run first and read its keep reasons; then remove from it with `--from-dry` (the proofs are not redone).
- The 84 not proven need the MC: either merge what is missing, or record that it is not wanted, then remove them by
  hand with `git worktree remove` (an untracked file makes it refuse; never `--force` on work nobody has looked at).
- The 27 with local changes are mostly empty-marker plus an untracked scratch folder (`scratch-*/`, `.scratch*/`,
  evidence not committed) or a finished lead's uncommitted MC-STATE edits: the same judgement applies.
- Rows kept only for the 24 h open-ticket rule (17 in dry 2) become removable a day later if still idle.
