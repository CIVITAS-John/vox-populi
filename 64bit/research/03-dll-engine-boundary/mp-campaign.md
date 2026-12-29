# The imperfect-channel campaign: profiles against session events (ticket 5444, epic 5393 T9a)

Written 2026-12-23 from 14:50 EST by impl-5444 (account A, branch `task-5444-mp-campaign-runner` from main 90b1ac6de9).
Design source: [architect-2026-12-08-multiplayer-supported-epic.md](../07-architecture-decisions/architect-2026-12-08-multiplayer-supported-epic.md)
sections 5.1 (the three fault classes), 5.3 (the profiles) and 6 (T9). Profiles as
[netshape.md](../06-tooling-and-workflows/netshape.md) 3 and `tools/netshape/profiles/` name them. What a verdict can
rest on: run_pair's exit codes and `pair.json` (`tools/mp/README.md`, `tools/mp/run_pair.py`), the oracles
([mp-oracles.md](mp-oracles.md)), the EXE's time-out ([mp-transport.md](mp-transport.md) 5). The cause list the failing
cells go to: [mp-fault-causes.md](mp-fault-causes.md).

**State: the OFFLINE part only.** The runner exists and is tested against a fake pair runner. No game, no relay and no
run_pair call has been made for this ticket. Nothing here is `[L]`. Marks: `[C]` checked by impl-5444 in code or by
its unit tests (named); `[I]` inferred.

## 1. The matrix

Six profiles against four session events, 24 cells. Each cell is one two-human network game on a Tiny map through
`tools/mp/run_pair.py` with the cell's profile between the two instances (`--profile`, through netshape's pairglue of
ticket 5428) and the cell's event scripted.

| Profile (netshape name) | What the channel does (netshape.md 3) | What the cell expects |
|---|---|---|
| `broadband` | 20 +/- 2.5 ms one way, 0.1 % loss, 20 Mbit/s | the game holds |
| `far` | 75 +/- 7.5 ms one way, 0.3 % loss | the game holds |
| `wifi-congested` | 30 ms with a tail, 3 % loss in bursts, 1 % reordered, 2 Mbit/s, a 2-5 s stall about every 180 s | the game holds |
| `slow-upload` | 30 +/- 5 ms, 0.5 % loss, side A (the host) sends at 1 Mbit/s | the game holds |
| `blackout` | as broadband, nothing passes for 20 s from 30 s after the window clock's start | the game may hold or drop the joiner: 20 s is on the EXE's time-out (mp-transport.md 5: about 20.0 s of silence) `[I]` |
| `blackout-90` | as broadband, nothing passes for 90 s | the joiner is dropped `[I]`; the drop must be clean |

| Event | The script (what run_pair must do; see 4 for what it can do today) | Target turn |
|---|---|---|
| `join` | the host opens the game, the joiner joins the staging room, both Ready, the host launches; both reach the target turn | 1 |
| `saveload` | both reach turn 2, the host saves a multiplayer save, both leave, the host loads that save as a network game, the joiner joins it, both reach the target turn | 3 |
| `resync` | both reach turn 1, the host presses Force Resync (runbook 3.20e), the joiner takes the host's save, both reach the target turn | 3 |
| `rejoin` | both reach turn 1, the joiner leaves the running game and joins it again, both reach the target turn | 3 |

**The window clock is armed at the event's own step** (netshape `--windows-start arm`): the joiner's join click
(`join`, `saveload`), the press of Force Resync (`resync`), the rejoin click (`rejoin`). A blackout therefore begins 30 s
after that step. `[I]` The EXE turns its time-out off while a game loads (`setTimeoutCheck(false)`, mp-transport.md 5),
so a blackout that falls wholly inside a load may never drop anyone; the cell's result says what it hit, and the
arm point is the first thing to change if every blackout cell passes unseen.

**Seeds.** Each cell has its own seed, derived from the campaign's master seed (`--seed`, recorded in `campaign.json`):
the first 31 bits of SHA-256 of `"5444:<master seed>:<profile>:<event>"`. The seed fixes netshape's decisions for every
packet (netshape.md 4), so a failing cell is replayed with the same network schedule; what the game itself does in
time is not fixed by it. A replay takes the seed from the table, not from the master seed `[C, test_campaign_cells.py]`.

## 2. The verdict rule (written before the code, 2026-12-23 14:5x EST)

The adapter turns one run_pair run into a normalised outcome: run_pair's exit code; `reached` (the event's script ended
and every instance showed the target turn); `dropped` (a player was dropped by a time-out, not by the script);
`crash` (a game ended by a crash: a crash record, the patch's popup, or run_pair exit 9); `diverged` (the oracles that
found a difference: gamesigns 14, statsdb 16, digest 18, savediff 19, and 5441's R1 oracle once merged); `harness` (a
reason the run could not judge the game); `evidence` (the run's `pair.json`). The cell's verdict is the first rule that
matches:

1. **INCONCLUSIVE** when the adapter raised, `harness` is set, or the exit code is one that says nothing about the
   game: 1 (an unexpected error in run_pair), 2 (refused before any change), 3 (claim refused), 12 (restore by hash
   failed), 13 (stopped on request), 4 and 5 (install, launch, click or main menu: before the network is used). Exit 12
   and 13 also **halt** the campaign: after 12 the instances are not in a known state (`run_pair.py --restore` first),
   13 is a stop. An inconclusive cell is run again at the next resume.
2. **FAIL, class "crash"** when `crash`: every crash gets a root cause (D185); its class (divergence, session or channel)
   is set when the cause is known.
3. **FAIL, class divergence** when `diverged` is not empty.
4. **FAIL, class channel** when `dropped` in a cell that expects the game to hold (broadband, far, wifi-congested,
   slow-upload).
5. **PASS-DROP** when `dropped` in a blackout cell, the exit is one of 0, 7 (join failed), 11 (turn not reached) or 15
   (the event's step failed), and for `rejoin` the dropped player came back (`reached`). A drop under `blackout` (20 s)
   is allowed; under `blackout-90` it is expected. A drop with any other exit (8 a box, 10, 17 not a clean end), or a
   `rejoin` whose player did not come back, goes on to rules 6 and 7.
6. **FAIL** when not `reached`: class session when the event's own step failed (exits 6, 7, 10, 15), class channel
   when the turn was not reached (exit 11, or exit 0 with `reached` false); other exits go on to rule 7.
7. **FAIL, class session** for any other non-zero exit (8 a box open, 17 not a clean end, an unknown code).
8. **PASS** otherwise. A `blackout-90` cell that passes without a drop is PASS with the note "held through 90 s", a
   finding against mp-transport.md 5's `[I]`.

Rule 3 also takes run_pair's exit code of an oracle (14 gamesigns, 16 statsdb, 18 digest, 19 savediff) when the
outcome names no oracle; the code-to-name map is checked against `tools/mp/oracles/` by a test.

A FAIL cell's class is the campaign's first reading `[I]`; the row in mp-fault-causes.md takes it over only with the
cause (mp-fault-causes.md 1). Unit tests: one per rule and per exit code (`test_campaign_verdict.py`) `[C]`.

## 3. The runner: `tools/mp/campaign/`

| File | What |
|---|---|
| `campaign.py` | the command: `run` (new, or `--resume`), `replay`, `stop`, `table`; exit codes in its docstring |
| `mpc_cells.py` | the matrix (`PROFILES` with what each expects, `EVENTS` with target turn, arm point and script), `cell_seed`, filters |
| `mpc_verdict.py` | `Outcome` (the normalised run) and `judge` (section 2) |
| `mpc_table.py` | the campaign folder: `campaign.json`, `cells.tsv`, `table.md`, `campaign.log`, the lock, `STOP`, the attempt folders |
| `pair_adapter.py` | **the only file that calls run_pair** (`RunPairRunner`: argv, the run, pair.json to `Outcome`, what an earlier attempt left to restore, run_pair's own `--stop`); `DryRunner` (no game, every cell PASS); **the run is a stub** (`FITTED = False`, `MISSING` lists what it waits for) |
| `tests/` | 129 tests, a fake pair runner in `conftest.py`, about 5 s, no skips `[C]` |

```
python -I tools/mp/campaign/campaign.py run --out <new dir> --seed <N> --host <copy> --join <copy> --build <installer.exe | layout dir> \
    [--installer <installer.exe>] --owner <claim owner> --ticket <id> --address <queue address> [--map tiny] [--oracles LIST] \
    [--profiles a,b] [--events x,y] [--only PROFILE/EVENT ...] [--runner run_pair|dry]
python -I tools/mp/campaign/campaign.py run --out <campaign dir> --resume [--take-lock]
python -I tools/mp/campaign/campaign.py replay --from <campaign dir> --cell <profile/event> --out <new dir>
python -I tools/mp/campaign/campaign.py stop --out <campaign dir> --by <who> [--why TEXT]
python -I tools/mp/campaign/campaign.py table --from <campaign dir> [--from <campaign dir> ...] [--tsv]
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/campaign/tests -q
```

Exit codes: 0 every cell PASS or PASS-DROP; 1 unexpected error; 2 refused (usage, a used folder, a held lock, a path in
a folder named `My Games`, `steamapps` or `Saves`); 3 a cell FAILed; 4 no FAIL but cells INCONCLUSIVE or not yet run;
5 the run_pair adapter is not fitted (nothing is written); 6 a resume halted on an attempt left to restore; 12 halted
after run_pair's exit 12; 13 stopped.

**The table** (`cells.tsv`, LF only, one row per cell, rewritten whole through a temp file after every change; `table.md`
the same as Markdown): `cell, profile, event, seed, state, attempt, verdict, class, rule, exit, reason, evidence, replay,
started, ended, runner`. `state` is `pending`, `running` (an attempt started and was never judged) or `judged`.
`evidence` is the attempt's `pair.json`, relative to the campaign folder (`cells/<profile>__<event>/a<N>/pair.json`, the
attempt folder is run_pair's `--out`). `replay` is the command that runs the cell again with its seed. `campaign.json`
holds the master seed, every cell's seed, the runner and run_pair's arguments, so `--resume` and `replay` need none of
them again. `[C, test_campaign_table.py]`

**Resume after a stop.** A cell is marked `running` with its attempt number before its run starts, and judged after it.
`--resume` runs, in table order, every `pending` and `running` cell and every `INCONCLUSIVE` one, each as a new attempt
in a new folder (earlier attempt folders are kept); PASS, PASS-DROP and FAIL cells are never run again (a FAIL is
re-run on purpose only by `replay`). Before a cell runs again, each of its earlier attempt folders is checked: a
`pair.json` with `to_restore`, or a `state.json` or `backup/` without `pair.json` (a run_pair that did not finish), halts
the resume (exit 6) and prints `run_pair.py --restore <attempt> --owner <owner>`. `campaign.py stop` writes `STOP`
into the campaign folder (the runner ends before its next cell, exit 13) and sends run_pair's own `--stop` to the
attempt that runs (its run ends through its teardown with exit 13, which halts the campaign). A runner that was killed
leaves its lock: `--resume --take-lock`. `[C, test_campaign_run.py: stop after 5 cells, then 19 run; an interrupted cell
runs again as attempt 2; a left state.json halts]`

**Replay.** `replay --from <campaign> --cell <p/e> --out <new>` makes a one-cell campaign with the source cell's seed and
run_pair arguments; `campaign.json` `replay_of` names the source folder, cell, attempt, verdict, class and seed. A failing
cell is replayed once to show it reproduces (the ticket's acceptance). `[C, test_campaign_run.py]`

**Two machines.** Each machine runs its own campaign folder with a filter (`--profiles` or `--only`) and the same
`--seed`; a cell's seed does not depend on the filter `[C, test_campaign_cells.py]`. `table --from A --from B` prints
both as one table for section 5.

## 4. What the live step needs (2026-12-23, `[I]` unless marked)

The adapter's real run is a stub; `campaign.py run` with the default runner refuses with exit 5 and writes nothing
`[C]`. Before it is fitted (`pair_adapter.py` only; `FITTED = True` after one live cell):

1. **Ticket 5441 merged**: the R1 oracle (`tools/mp/oracles/r1.py`) and its exit code join rule 3 and `ORACLE_EXITS`.
2. **`run_pair --profile` working** (ticket 5428, `tools/netshape/pairglue.py`; blocked on 2026-12-23): no profile other
   than `none` runs through run_pair today (`pair/profile.py`). run_pair refuses `--profile` with `--role host|join`, so
   the cells run as one-machine pairs (`--role both`, two test copies on one machine, netshape on 127.0.0.1); "on oldpc
   and the laptop" means each machine sweeps its share.
3. **A seed for the relay**: run_pair has no `--seed`; pairglue must hand it to `netshape run --seed`.
4. **The window clock armed at the event's step** (`--windows-start arm`, section 1): today a relay's windows count from
   its first traffic.
5. **The event scripts in run_pair**: `flow.SCRIPTS` is `("sanity",)` `[C, flow.py read 2026-12-23]`; `join` is
   run_pair's own flow with `--to-turn 1`; `saveload`, `resync` (the press as in runbook 3.20e) and `rejoin` are new
   (tools/mp/pair, another ticket's touches).
6. **A drop witness in pair.json** (a player dropped by the time-out, told apart from a scripted leave) and an
   `event_ok` key; `outcome_from_pair` reads both, absent they read "not dropped" and "event ok".

Then the sweep: 24 cells on a Tiny map, one run_pair run each. From run_pair's measured times (runbook 3.20a/3.20e: menus
to game about 9 min, restore 2 min, a Force Resync to turn 6 about 6 min) a cell takes about 12 to 20 min, so the
round is about 5 to 8 h of machine time split over oldpc and the laptop, plus the replay of each failing cell; agent
time about 3 to 4 h with the fitting. Then each FAIL becomes a row in mp-fault-causes.md with its class and a ticket
draft with its root-cause plan (D185), sent to lead-5393.

## 5. Round 1 table

Empty until the live step. Each row: cell, profile, event, seed, attempt, verdict, class, exit, reason, evidence path,
replay command.
