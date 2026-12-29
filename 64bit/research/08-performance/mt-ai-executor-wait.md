# The MT AI executor's wait for helpers that never started (ticket 5844, epic 5628)

Written 2026-12-19 by impl-5844. The executor is C1's ([mt-ai-c1.md](mt-ai-c1.md)), the rules of the port are in
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 8. `[C]` read in the code, `[L]` run, `[I]` inferred.
Lines are those of `VP64MtAi.inl` at fork commit `dea0fcb57`.

## 0. In brief

- **The fault** (found by impl-5635): after the last job of a batch the game thread waited for every helper it had called, also
  for one that had never got a core and had nothing left to do (line 293, `WaitForThreadpoolWorkCallbacks(ticket, FALSE)`).
  On a busy PC a batch of 0.06 ms then took 1 to 3 ms.
- **The fix**: `TRUE` in that one call. Helpers that have not started are dropped, running ones are still awaited.
  Results are the same by reading (section 1) and in every run (sections 2 and 5).
- **Measured on oldpc** (section 4.2, 24 rounds): with every core busy a batch of 27 us of work took 17.0 ms with the old wait and 0.028 ms
  with the new one, a batch of 15 ms of work 20.6 and 17.0 ms. **The gain is for a PC under full load only.** On an idle PC there is
  no gain, and no cost was seen: excluded above 1 us for short batches, not excluded up to about 2 % for long ones.
- **No turn time was measured**: what this is worth in a turn is open. Under full load lanes still do not make short batches faster than one lane.
- **Not fixed by it**: a helper that has started and loses its core (section 6).

## 1. Why dropping them is safe `[C]` (impl-5844, read in the executor and in every caller)

| Question | Answer |
|---|---|
| Does anything count on a callback having run? | No. A lane's fields are set before the submit (`reset`, 274-275). A helper that came late and one that never came both leave `completed` 0 and add 0 to `completed`, `helperJobs` and `helperLanes` (203-212). The batch is good when `completed` equals the number of jobs (296). A callback touches no reference, ticket or generation number. The only trace is the lane's `thread`, read only for a lane that did a job |
| The next batch uses the same work objects | After the call none of their callbacks is pending or running, with `TRUE` as with `FALSE`, so `reset` meets no late helper |
| Is the dropped helper's share always done? | Yes. A helper has no share of its own: jobs are claimed one by one from one cursor, and the game thread leaves its loop only when the cursor is past the last job (184-186). What a running helper has claimed is awaited |
| A job that throws | On the game thread, jobs may then stay undone, but `error` is set and the batch returns false in both versions; every caller drops the output. C2 also throws its finders away, as before |
| Is the result the same for every order? | A dropped helper is the same as a helper that started after the last job was claimed, which the old code already allowed. No new order of jobs arises |
| Who calls what | C2, C3, C4, C6 and C7a (sight pass) use `Run` only. `RunWithOwner` goes through the same `CpuPool::run` and nobody calls it. `Begin` and `Join` have no user either |

**The background ticket must keep `FALSE`** (`AsyncTicket::State::drain`, line 418): the thread that calls `Join` does no jobs of
that batch, so a dropped helper's jobs would be lost. It has the same wait without a limit. Both places carry a comment that
says so. Before an item uses `Begin`/`Join`: let the owner take jobs in `Join` first, then drop the rest.

## 2. The host test: the old wait fails, the new one passes `[L]`

`server/evidence/5632/test/run_wait_test.py --src <tree> --name <n> --out <dir> [--asan] [--expect-old]` (seconds, no DLL, no
game). Log: `server/evidence/5844/wait_test.log`. clang-cl x64 and MSVC ASan x64.

- **Without any load program**: the process on one core, the game thread above the helpers, 200 batches. No helper can start
  before the game thread has done every job. Old wait: 1575 of 1575 helpers are started after the work is done and awaited.
  New wait: 0. Results right in both. This is the one case the old code fails.
- The others pass on both: a helper that holds a job is awaited with its result; 30,000 batches of changing width over the
  same work objects equal the serial values; a batch after one with a throwing job; a background ticket loses no job.
- 5632's executor test on the new code: PASS 13/13 (clang-cl at 7 lane settings, ASan at 2), the same checksum
  `286ec6f227e97ca5` as before the change.

## 3. Batch times on the workstation `[L, 2026-12-19 14:35-14:39 EST, grade B: shared machine, an indication]`

`bench5844.py`: both builds of a cell one after the other (in this set always in the same order, a fault: section 4.1), 6 rounds; 8 logical processors
(mask `ff0000`, E-cores), load program (8 computing threads) and test both below normal priority; 0.2 ms of other work between batches.
`g6` = 2 jobs (C4's shape), `s16` = 16 short jobs, both about 60 us of work on these cores; `g4` = 38 jobs, about 37 ms
(C3's shape). Microseconds, medians over the runs; whole table: `server/evidence/5844/workstation/table.txt`.

| Beside the load | one lane, mean | 8 lanes, old wait: mean / median / p95 / p99 | 8 lanes, new wait |
|---|---|---|---|
| g6 | 94 to 101 | 1749 / 840 / 5173 / 9311 | 99 / 62 / 179 / 991 |
| s16 | 88 to 91 | 1532 / 429 / 4986 / 7879 | 81 / 62 / 89 / 523 |

In 98 and 87 to 92 per cent of these batches no helper had done a job. `g4`, and everything without the load, showed no difference
that stands out from the noise of the shared machine.

## 4. Batch times on oldpc

Rule, written before the job (2026-12-20): one interleaved set, 12 rounds, the difference per round of the two builds with its 95 % interval.
**A gain** is claimed for a cell when the interval of the mean stays below 0. **No cost** on the idle machine is claimed when the upper end
of the interval of the median stays below 2 % or 1 us of the old wait's. The one-lane cells use no helper: they show the noise.
Everything is reported, also what goes the other way.

### 4.1 First set (job 20261220-015516-de74, 2026-12-20 01:56-02:05 EST, `[L]`)

`wait_before.exe` `c625a6de` (executor of `dea0fcb57`), `wait_after.exe` `c73c26ea`; 8 logical processors, load and test at normal priority,
12 runs per build and cell, 432 runs, one checksum per shape. Quiet proof: alone, foreign CPU 0.055 cores (limit 0.10), one of 17 windows
over its bound (the first 30 s, 0.34 cores), so `undisturbed` is false. Microseconds, medians over the runs; the difference is the mean over
the rounds with its 95 % interval. Whole table with the longest batches: `server/evidence/5844/oldpc-de74/table.txt`.

**A fault of this set, found after it**: the order of the two builds was meant to change by round and did not. With one lane the old
build always ran first, with 8 lanes always the new one (the workstation set of section 3 has the same fault). So the order is mixed with the
build. It cannot make the differences under full load (12 per cent to 650-fold, and the one-lane cells show nothing), but **differences of a few
per cent, so the question whether the change costs anything on an idle machine, are not answered by this set**. The script is mended;
section 4.2 is the repeat.

| Load | Shape, work on one lane | Old wait, 8 lanes: mean / median / p95 / p99 | New wait, 8 lanes | New - old, mean |
|---|---|---|---|---|
| all cores | g6, 27 us | 17,728 / 15,427 / 31,071 / 31,135 | 27.1 / 26.7 / 26.9 / 28.6 | -17,416 us (-18,231 to -16,601) |
| all cores | s16, 27 us | 1,621 / 35 / 15,414 / 31,046 | 35 / 27 / 28 / 37 | -2,307 us (-3,480 to -1,134) |
| all cores | g4, 15 ms | 19,845 / 15,454 / 31,378 / 46,619 | 17,421 / 15,161 / 34,421 / 47,143 | -2,410 us (-3,162 to -1,657) |
| half | g6 / s16 / g4 | 21.5 / 19.5 / 4,010 (means) | 21.5 / 19.4 / 4,006 | +0.16 / +0.07 / +4.8 us, all intervals hold 0 |
| none | g6 / s16 / g4 | 21.1 / 17.5 / 2,071 (means) | 21.4 / 18.2 / 2,072 | +0.18 / +0.21 / +10.8 us, all intervals hold 0 |

**Why the numbers move**: under full load no helper did a job in any g6 batch of either build (`no helper job` 100 %), and the game thread
did the 27 us of work itself. The old build then waited for the helper's first turn on a core: the medians are 15.4 ms and the
p95 31 ms, one and two time slices of Windows `[I]` (the slice length was not measured separately). The new build drops that helper.
With half the cores busy a helper finds a core at once and there is nothing to drop. One lane: no difference in any load.

**Under full load 8 lanes are now as fast as one lane for the short shapes, not faster** (27 us both); for g4 17.4 against 18.9 to 19.2 ms.
On idle cores 8 lanes save 5 to 9 of 26 us on the short shapes and 12.8 of 14.8 ms on g4.

By the rule above, "no cost on the idle machine" is not claimed from this set: for s16 the interval of the median reaches +1.83 us (over
both limits), and the order fault touches all three shapes.

### 4.2 Repeat with the order mended

Rule, written before it runs: the rule above for the idle cells, 24 rounds, loads none and all, the order of the builds alternating in every
cell (checked in the data). Both sets are reported, whatever comes out.

**Result** (job 20261220-035822-1946, 2026-12-20 03:59-04:11 EST, `[L]`): same two programs, 24 runs per build and cell, 576 runs, one checksum
per shape; each build ran first in 12 of the 24 rounds of every cell and load (counted in the data). Alone, foreign CPU 0.053 cores (limit
0.10), but 6 of 24 windows over their bound (up to 0.75 cores), so `undisturbed` is false. Table: `server/evidence/5844/oldpc-1946/table.txt`.

| Load | Shape | Old wait, 8 lanes: mean / median / p95 / p99 | New wait, 8 lanes | New - old, mean (95 %) | New - old, median (95 %) |
|---|---|---|---|---|---|
| all cores | g6, 27 us | 16,962 / 15,426 / 31,068 / 31,128 | 27.6 / 26.7 / 26.9 / 28.9 | -17,549 us (-18,123 to -16,974) | -15,404 us |
| all cores | s16, 27 us | 2,020 / 35 / 15,444 / 31,069 | 43 / 27 / 27 / 31 | -4,928 us (-7,316 to -2,541) | -3,399 us (-5,940 to -858) |
| all cores | g4, 15 ms | 20,638 / 15,449 / 31,906 / 46,679 | 16,965 / 15,153 / 31,657 / 46,931 | -3,169 us (-3,958 to -2,381) | -320 us (-449 to -191) |
| none | g6 | 21.2 / 20.9 / 22.0 / 24.8 | 21.2 / 20.9 / 22.4 / 25.1 | +0.07 us (-0.17 to +0.31) | +0.05 us (-0.14 to +0.23) |
| none | s16 | 18.2 / 17.8 / 22.1 / 24.1 | 17.9 / 17.6 / 21.1 / 23.7 | -0.32 us (-0.78 to +0.13) | -0.29 us (-1.08 to +0.50) |
| none | g4 | 2,073 / 2,048 / 2,241 / 2,455 | 2,073 / 2,048 / 2,309 / 2,454 | +2.2 us (-17.4 to +21.8) | -0.03 us (-43.5 to +43.4) |

- **The gain under full load is confirmed** for all three shapes, with the order alternating. The one-lane cells show no difference.
- **No cost on the idle machine: claimed for g6 and s16** (upper ends +0.23 and +0.50 us, under the rule's 1 us).
- **For g4 the rule is missed, narrowly**: the upper end is +43.4 us, 2.1 % of 2,048, against 2 %. No difference was seen (20 of 24 pairs
  of medians agree within 1 us); the width comes from two slow runs, one of each build (rounds 0 and 21). So for long batches: no cost
  seen, a cost of up to about 2 % not excluded.
- **The tail is not gone**: the longest batch of the new build under full load was still 47 ms (g6, s16) and 61 ms (g4), and the
  p99 of g4 did not move. One-lane runs have batches of 16 to 62 ms too: the game thread itself loses its core. Section 6 holds.

## 5. D24 and the branches

**D24 tiny PASS at 8, 16 and 1 lanes** `[L, workstation, 2026-12-19 14:54-15:08 EST]`: writer, behaviour and cross-load, each arm against
the pin's x86 twin `115de941` (the pin's own code, so equal to every key off). x64 fast DLL `fb187f86`, built from C4 + C3 + this patch (errors 0,
unresolved 0, narrowing 0 new), keys `AiParallelDistance` and `AiParallelTacticalTargets`. 52 map updates with 860 searches ran on the lanes
in every arm; no batch failed or was refused. On tiny C4's short batches stay on one lane (its limit is 4096 plots).
Reports and counters: `server/evidence/5844/d24/`.

**D24 standard PASS at 8 lanes** `[L, workstation, 2026-12-20 01:42-02:12 EST]`, same DLL and keys. It repeats the arm in which the old wait
took 46 s ([mt-ai-c4.md](mt-ai-c4.md) 12.6). Executor time in C4's batches (the wall time inside `Run`; the counters file is written
outside it), two jobs and about 0.04 ms of work each:

| Arm, all D24 | Wait | Batches | Executor time | Per batch in the three long runs | Machine's load |
|---|---|---|---|---|---|
| 1 lane (5635) | old | 28267 | 1.1 s | 0.04 ms | not recorded |
| 8 lanes (5635) | old | 28267 | 46.0 s | 1.0, 1.1 and 3.1 ms | not recorded, the desk at its fullest |
| 16 lanes (5635), the same code here: one helper | old | 28267 | 1.7 s | 0.05 to 0.09 ms | not recorded |
| **8 lanes (5844)** | **new** | 28154 | **1.5 s** | 0.053, 0.063 and 0.046 ms | 63, 86 and 81 % busy on average; 90 % or more in 0, 40 and 36 % of the samples |

**This does not prove the cure by itself**: the old wait also took only 1.7 s in a quieter hour, and the load of the 46 s run is unknown.
It shows that the long waits did not come back on a machine that was 81 to 86 % busy. The proof of the cause is the pair of builds side by
side (sections 2 to 4). With the new wait 8 lanes were still not faster than one lane for batches this short.
C3's 173 map updates (7,790 searches) ran on the lanes too, 0.89 s in all.

**The patch**: `server/evidence/5844/patches/0001-*.patch`, one commit on `dea0fcb57` (local fork branch `mt-ai-c1-wait`), layer speed
as C8's rows in `carry.tsv` (the row as text: `server/evidence/5844/carry-lines.txt`). Applied to the head of each branch that carries the executor (`git apply --cached`,
tried 2026-12-19); all hold the same file (blob `0e97195796`) and give the same result:

| Ticket | Branch | Head | Patch |
|---|---|---|---|
| 5633 C2 | mt-ai-c2 | `0b5278b62` | applies |
| 5634 C3 | mt-ai-c3 | `bd96a910e` | applies |
| 5635 C4 | mt-ai-c4 | `a3a9efb2f` | applies |
| 5637 C6 | mt-ai-c6 | `52294494d` | applies |
| 5638 C7a | mt-ai-c7a / -b10c / -lean-b10c | `a94bcd9e7` / `7591afa5e` / `ff2f4162f` | applies |
| 5639 C7b | mt-ai-c7b | `46d23c009` | applies (its items use no lane) |

On the two beta 10 branches of 5638 C1 is the commit `29999c24d`, the same content on the pin `f3ecf56a4`.

## 6. Not covered: a helper that has started and loses its core

The game thread still waits without a limit for a helper that (a) holds a job when another program takes its core, or (b) has
just started and not yet found that nothing is left. On a full machine Windows may keep it off the core for one or more time
slices. (a) cannot be cut: the job's output is needed and only that thread has it. (b) could be. Follow-ups, none built:

1. **Wait only for lanes that hold a job** (bounds b): each lane marks a claimed job before it runs it and clears the mark after;
   the game thread waits for marked lanes only and leaves the work objects to the next batch. The batch record (`CpuWork`) lives on the game
   thread's stack today; a late helper would read it after the return, so it must move into the pool with a batch number.
   More code and a new race to prove; only if the counters still show a tail.
2. **Fewer helpers on a busy PC**: never more than the cores that are free. Windows gives no cheap count of free cores per batch; a
   cheap stand-in is the executor's own history: when the last batches were done with no helper job, call fewer helpers (one,
   then none, a probe from time to time). Results do not depend on the lanes, so it is safe for the game. It also saves the cost
   of calling helpers in vain.
   **Tried 2026-12-22 (ticket 5923): correct, but NO GAIN on oldpc, so not proposed for the layer: section 6.1.**
3. **A floor of work per batch** (5633 has one: at least 8 searches). On idle cores 27 us of work gains 5 to 9 us, on a full PC
   nothing (section 4), so items with such batches have little to win from lanes. This needs no new code in the executor.
4. **A smaller last job**: hand out long jobs first, so that the last job claimed is short. Helps the wait for a helper that is
   running, not one that has lost its core.

### 6.1 Fewer helpers on a busy PC (ticket 5923, impl-5923; design of 2026-12-21, tests, D24 and timing of 2026-12-22: NO GAIN, not proposed)

**In brief**: on a full PC the patch calls 670 helpers instead of 7,000 per 1,000 short batches and the batches take no less time. 5844's extra cost of
8 lanes for s16 did not repeat, so there was little to win; the rare long batches are as long with one lane. Leave `VP64MtAi.inl` as 5844 left it. The patch stays in the evidence folder.

Patch: `server/evidence/5923/patches/0001-*.patch`, one commit on the layer's head `6be5d2a97a` (local, not on the fork); it gives the same change on
`fdab511bc` `[C]` (both tried with `git apply`). Only `VP64MtAi.inl`. No key of its own: it works only where an item's key and lanes are on.

**The rule**, per kind of batch (the name an item gives `Run`; one call site each):

| State | Helpers called at the start | Leaves it |
|---|---|---|
| all (also after a load: `Stop` drops the pool and its histories) | all | 4 batches in a row without a helper job: to one |
| one | 1 | 4 more without a helper job: to none; one helper job: to all |
| none | 0, and 1 in every 16th batch (the probe) | one helper job: to all |

- **The late call.** A batch that called fewer looks at the clock after each job of the game thread; after 100 us, with jobs still unclaimed, it calls the
  others. A helper job then restores "all" at once. So **a stale history costs a long batch at most 100 us and the job in hand** (about 0.5 ms for
  C3's shape on oldpc `[I]`, 5844's 15 ms over 38 jobs), whatever the state remembers from before a load or the last turn. Short batches
  end before it; for them it costs at most what a helper saves, 5 to 9 us (section 4), until a probe finds a core. No clock or turn number ages a history:
  the late call and the probe do that work.
- **Results cannot depend on it** `[C, read]`: `atStart`, the late call and `note` decide which threads are asked, nothing else. A helper not called is a
  helper that never started, which section 1 shows to be harmless; jobs write their own slots; the game thread leaves its loop only when every job is
  claimed; `Report.lanes` stays the number asked for, so the items' counters do not move. Lane numbers stay below the number asked for (the finders
  per lane exist).
- **One history per kind**, because the items differ: C4 has thousands of 60 us batches between C3's 15 ms ones. The pointer of the name is compared and
  never read. A ninth kind has no history and always calls all.
- **Not touched**: a batch with a failed job is not counted; `RunWithOwner` and the background ticket always call every helper.
- **Cost on an idle PC** `[I]`: up to 8 pointer compares a batch. There the state stays "all": in 5844's idle runs at most 0.9 % of a run's batches had
  no helper job, and four in a row are needed.
- **Weak spots** `[I]`: (1) a kind that mixes 8 or more short batches in vain with a long one pays the bound at every long one, also on an idle PC whose cores wake slowly (which kinds could: below);
  (2) with some cores free every helper is still called; (3) a helper that gets a core for one job on a full PC restores "all" for 8 batches.

- **The clock's cost.** It is read only while a batch has called fewer helpers: once at its start and once after each job of the game thread while a job is left
  (g6 2 reads, s16 16, at most C3's 38). With every helper called, so on an idle PC, it is not read. A read is about 25 ns where Windows uses the
  processor's counter `[I]`, so about 0.4 us in s16's 27 us; where it uses a slower timer it could be about 1 us a read `[I]`. The timing measures it on the shortest batches
  (`timing-rule-add1.txt`, point 5: no helper called against one lane, upper end below 1 us, or the patch is refused).
- **Does one of today's kinds mix short batches in vain with long ones?** None of the two in the layer. 5844's own sets hold one shape per kind and cannot say it; the
  counters of its D24 and of the items' tickets do:

  | Kind | Recorded | Short ones in it? |
  |---|---|---|
  | `distance-path` (C3, in the layer) | 5844's D24 tiny, one lane: 860 searches in 52 batches, 308 ms, so 0.36 ms a search on the smallest map; huge 54 ms a batch | no: one search is already past the 100 us `[I]` |
  | `trade-paths` (C2, in the layer) | at least 8 searches a batch; 0.89 ms a batch on tiny and standard with 8 lanes (348 batches, 5633), 1.46 ms on the huge save with 4 (3,924) | none seen; means only. With the test switch `C2_MINJOBS=1` yes (322 of 396 batches had 1 to 3 searches), so the D24 arms run the mix |
  | `tactical-targets` (C4, not in the layer) | two jobs; 0.05 ms a batch on standard (5844), 0.20 to 0.22 ms on the huge save (5635) | possible: short and longer ones; no times of single batches were kept |

  C4's shape has a host case (short ones in vain between long ones). With two jobs only one helper is ever held back, and it is called after the first job. C6 and
  C7a's sight pass are outside the layer too and were not looked into: whoever brings one in checks this table first.

**What there is to win** `[L]`, read from 5844's set 1946 (24 rounds, full load, 8 lanes with the new wait against one lane, run means): s16 +15.8 us a
batch (sd over the rounds 18.9), g6 +0.7 us (sd 18.3), medians +0.15 and +0.10 us. The cost of helpers called in vain is therefore not the call
(tenths of a microsecond) but rare batches of 15 to 47 ms, in which a helper started and lost its core. So the gain can only be small per batch and lies in the tail.

**Rule of the timing**: `server/evidence/5923/timing-rule.txt` and `timing-rule-add1.txt` (the clock), both committed before any data. Tests: `test/helpers_test.cpp` with `run_helpers_test.py` (the
submit is counted and can be dropped, the clock is the test's: a full machine without one). D24 tiny at 8, 16 and 1 lanes and once on 8 processors that
a load keeps busy, where the counters must show batches with fewer helpers: `place_5923.sh`.

**Results without timing** `[L, workstation, GAP 5923 #55090 to #55122, 2026-12-22 02:44-02:53 EST, beside other work: no time of it counts]`

- **Host test** (`host_test.log`): the old tree fails 28 of 123 checks, only those of the rule, with every result right; the patched tree passes 123 of 123, both with clang-cl
  and MSVC ASan. Calls with no helper getting a core: 7 7 7 7 1 1 1 1, then 0 with a 1 in every 16th. 30,000 random batches, some 10,500 of them with fewer helpers: 0 wrong.
  5844's wait test and 5632's executor test (13 of 13) pass on the patched tree.
- **D24 tiny PASS in all four arms** against the pin's 32-bit DLL `00bf7f59` (x64 fast DLL `754fce78`, A2 `6be5d2a97a` and the patch; server `818bca6b`; both keys, `C2_MINJOBS=1`),
  the items' counters equal in all arms (416 trade batches, 56 distance maps, 0 refused, 0 dropped). Files: `server/evidence/5923/d24/`.

  | Arm | Batches | Helpers called | Helper jobs of 2,065 | Batches with fewer at the start | of those, the rest called late |
  |---|---|---|---|---|---|
  | 8 lanes | 472 | 1,055 | 1,388 | 0 | 0 |
  | 16 lanes | 472 | 1,418 | 1,446 | 0 | 0 |
  | 1 lane | 472 | 0 | 0 | 0 | 0 |
  | 8 lanes on 8 processors kept busy by a load | 472 | 816 | 492 | 282 | 113 |

  So the rule really worked in the games of the busy arm and changed nothing in them. With free cores it never called fewer.
- Not run: D24 standard and huge, a live game.

**Timing: NO GAIN** `[L, oldpc, job 20261222-035041-cb6c, TB_GRANT #55126, 2026-12-22 03:51-04:19 EST]`. `judge5923.py` with the two frozen rules; data, `judge.txt` and the
quiet proof in `server/evidence/5923/oldpc/`. After - before in microseconds a batch, 95 % interval over the rounds:

| Point of the rule | Result | |
|---|---|---|
| 1 gain, full machine, s16, 8 lanes, mean (40 rounds) | 36.21 to 39.95: **+3.74 (-0.36 to +7.85)** | **not shown** |
| 2 harm, full machine, 8 lanes, mean | s16 as above; g6 -1.55 (-4.85 to +1.76); g4 -229 (-560 to +103) of 17,094 | none shown |
| 3 idle machine, median (60 rounds) | g6 -0.01 (-0.07 to +0.04); s16 +0.04 (-0.22 to +0.30); g4 -6.3 (-19.3 to +6.7) of 2,055 | holds |
| 4 long batch with a stale history, idle, mean (20 rounds) | +381 (+371 to +391), bound 500 | holds |
| 5 clock and bookkeeping, no helper called against one lane, median | g6 0.00; s16 +0.22 (+0.20 to +0.24), bound 1 | holds |
| Reported: short batch with a stale history, idle, median | g6 +5.05 (+5.03 to +5.07); s16 +9.47 (+8.99 to +9.96) | the helper's saving, lost until a probe |

- **Why there is no gain.** The rule did its work (count cell, s16: 7,000 helpers called per 1,000 batches before, 670 after), but there was nothing to win. Looked up after the
  verdict, so description only: 8 lanes against one lane with *before* cost s16 +0.75 us (-1.98 to +3.49), where 5844's set 1946 had +15.8 with a spread of 18.9 over its 24 rounds. The
  longest batch of a run is a time slice (median 15.7 ms) with one lane as with eight: the game thread loses its own core, helpers or not. The 15.8 us did not repeat;
  why is not known. g6 before had +4.08 (+1.40 to +6.75), not a claim of the rule; the patch's own g6 difference (point 2) does not show a gain there either.
- **How sure.** The half-width is 4.1 us, so a gain above 0.4 us a batch lies outside the 95 % interval. A loss of up to 7.9 us is not excluded; the point estimate is on that side.
- **Quality of the set.** Not void: every round there, order alternating, checksums equal. The job ran alone, foreign CPU 0.048 cores on average, but the runner's `undisturbed` is false: 10 of 54 windows
  over the bound. None lies in the full cell but the last 11 s of its 15 min; four lie in idle (at most 0.64 cores), six in the last 3 min (stale, short, count: up to 2.1 cores, nearly all of it
  not attributed to any process; probably the bench's own programs, which live for less than a sample there `[I]`).
- **If someone comes back to this**: s16 at full load needs a cause that shows with 8 lanes and not with one.
