# Tier F, the full validation tier: plan and first stages (epic 0630 M3, step 1)

Ticket 5999, 2026-12-23. Decisions D220, D221, D118, D240. Builds on [validation-tiers.md](validation-tiers.md) (hotfix) and
[validation-tiers-m2.md](validation-tiers-m2.md) (intermediate); design:
`../07-architecture-decisions/architect-2026-11-20-validation-tiers.md` section 6, column F. For the release owner the short
form is `docs/RELEASE-TIERS.md`.

**State.** The plan and the three stages that no smaller tier has are written and tried offline with stand-ins: the failure
cases (`d118`), the long soak (`soak`) and the hook for the multiplayer soak (`mp`, dormant). No full run, no 24 h run and no
failure case has been started; only the owner starts tier F (D221).

## 1. How it is started, and what stops it

One program, `tools/hi/phase/tierf.py`: `plan`, `d118`, `soak`, `mp`, `verdict`, `payload` (commands: runbook, "Tier F").

- **The owner's word is an entry, not a flag.** A real stage needs `--owner-ok N`. N is a queue entry written by `MC` with a line
  that begins `OWNER OK: TIER F <tag>` for this very tag. The program reads it from the queue store; an entry by anyone else
  (MC-B too), of another tag, or a store that cannot be read refuses the start (exit 2). Number, author and line go into every
  record, and `verdict` reads the entry again and prints it.
- **`--rehearsal`** is the only other way in: one failure case, or at most 2 client turns, or at most 100 headless turns within
  30 min. A rehearsal, like a run with stand-ins (`--tools`), never counts in a verdict.
- Before each part it looks for `<out>/STOP` and asks the desk (`desk_slots.py --launch`). A hold, or a desk that cannot be read,
  ends the stage with exit 3; the same command goes on later and does not repeat a part that passed on the same inputs.
- Exit codes: 0 PASS, 1 error, 2 refused, 3 HOLD, 6 FAIL, 8 a box is open (nothing pressed, nothing removed), 9 dormant.
- `verdict` covers these three stages only. It is PASS when `d118` and `soak` each have a counted PASS; `mp` may be dormant and is
  then printed as NOT RUN.
- The desk place on 0136 and the grant for a test machine are still needed; the program does not replace them.

## 2. The plan

Printed by `tierf.py plan` from `tools/hi/phase/tierf_plan.json`. Minutes are instance-minutes: `[L]` measured in an intermediate
take or a named ticket, `[I]` estimated. A lane works off its stages on its places; a phase lasts as long as its slowest lane.

| Lane | Machine | Places | |
|---|---|---|---|
| build | workstation | 1 | one build at a time beside nothing else |
| heavy | workstation | 1 | suites alone: beside game stages they ran 6 to 10 times slower |
| headless | workstation | 2 | two of the nine headless places |
| game | workstation | 6 | six of the seven game places (D354) |
| laptop | laptop | 1 | a grant for each job |
| oldpc | oldpc | 1 | a grant for each job; the popup is never shown on the workstation |

**Phase 1: Builds and pack, about 135 min**

| Stage | Lane, min | What runs | Passes when | Proves beyond the smaller tiers |
|---|---|---|---|---|
| builds | build, 120 [I] | every program from its source, both variants (22 and 43 civilisations): the 64-bit and 32-bit DLLs, server, proxy, compositor; nothing adopted or carried | each build ends 0 and its files' hashes go into the record | the release's sources give the release's programs; the smaller tiers adopt a DLL by its hash |
| pack-installer | build, 15 [I] | the pack and the installer from these builds | the pack's own checks; the installer's content equals the pack | as in the intermediate tier, on programs that were all built now |

**Phase 2: Suites and offline checks, about 160 min**

| Stage | Lane, min | What runs | Passes when | Proves beyond the smaller tiers |
|---|---|---|---|---|
| suites | heavy, 120 [I] | every suite of areas.json, the whole test folder of the release tools, the proxy and server tests with the address checker on | no failure; a pass on a second run is listed | memory faults that do no visible harm; the release tools' whole folder, which the intermediate tier leaves out |
| offline | heavy, 40 [I] | narrowing, boundary census, model, purity and the barriers, all fresh | as in the intermediate tier | none of these results was carried |

**Phase 3: The checks the intermediate tier has, all fresh, and the sweeps, about 217 min**

| Stage | Lane, min | What runs | Passes when | Proves beyond the smaller tiers |
|---|---|---|---|---|
| savetest | headless, 74 [L] | the save test, both variants, fresh (37 min each) | the saves of both DLLs are equal | as in the intermediate tier, with the 43-civ variant |
| wholegames | headless, 217 [L] | whole games on both DLLs, both variants, four maps and the 30-civilisation map (90 and 127 min) | the same game on both DLLs | fresh whole games of both variants in one take |
| fixchecks | game, 25 [I] | the fix checks and the live terrain check | as in the hotfix tier | as in the smaller tiers |
| scenes | game, 74 [L] | the scene library and the fidelity report against stock | rules A and C of the scene gate; the report has no unexplained difference | the comparison with stock is made now, not carried |
| journeys | game, 190 [I] | both release journeys: product route as mods and as modpack, stock route fresh, the 43-civ variant, and the old EXE build 4390913 on both routes | every journey passes both routes; removal leaves the player's files | the modpack form and the old EXE build on the full journeys; stock played now |
| sweeps | game, 624 [L] | the interface sweep on six saves (ancient Tiny, medieval Large, modern Huge, atomic Huge, near a victory, 43 civilisations), product and stock, 52 min each | no fault that only the product has | five states of the game and the stock partner of each; the intermediate tier sweeps one save on the product |
| modpack | game, 60 [I] | the modpack smoke and one sweep on it | as in the intermediate tier | the interface under the modpack form |
| flash-pacing | laptop, 67 [L] | the flash and the frame pacing gates (55 and 12 min) | their own gates | as in the intermediate tier |

**Phase 4: What only the full tier has, about 162 min**

| Stage | Lane, min | What runs | Passes when | Proves beyond the smaller tiers |
|---|---|---|---|---|
| explorers | game, 720 [I] | twelve explorer sessions, their charters chosen by the calls across the DLL boundary that nothing before has used | no product fault; each session's trace is kept or retired with a reason | calls no scripted journey makes |
| loads | game, 90 [I] | 20 loads and 20 quick loads in one session each | all load, no growth from load to load beyond the ledger's limits | faults that need many loads in one process |
| setups | game, 80 [I] | eight set-ups of a new game (map, size, speed, era, options) | each starts and plays ten turns | set-ups that no saved game holds |
| ledger-pair | game, 60 [I] | the metrics ledger's pair, stock and product, and the candidate's arm of the stress row | inside the ledger's limits | the memory and time figures of this very release |
| soak-client | game, 25 [I] | tierf.py soak, client arm: 30 AI turns on a huge save on the installed product | tierf_soak.py: every turn, pictures on the way, no box, no error report, no lost fight, no LOUD line that is not on the list | 30 turns in one process on the largest map, and every LOUD line in all three logs of the patch explained |
| soak-headless | headless, 15 [L] | tierf.py soak, headless arm: 100 turns of the same save (measured 2026-12-23: 7.2 min, 4.3 s a turn; earlier runs 6.6 and 7.7) | tierf_soak.py: every turn, the server's own end, no LOUD line | 100 turns on from a late, huge game; the whole games of the smaller tiers begin at turn 0 |
| windows | laptop, 60 [I] | window abuse: focus, load and AI-turn pairs with alt-tab and minimise | no product fault (PHASE.md item 36) | the window's states during a load, a save and an AI turn |
| d118 | oldpc, 61 [I] | tierf.py d118: six failure cases (server missing, pack of another DLL, renderer off, compositor missing, server ended, server hung) | tierf_d118.py: the game ends, the report names this fault, the popup is on the screen, the patch stays on, everything is put back | that a failure gives the popup and the report, never a broken game (D118); no smaller tier makes a failure |

**Phase 5: Alone on the quiet machine, about 30 min**

| Stage | Lane, min | What runs | Passes when | Proves beyond the smaller tiers |
|---|---|---|---|---|
| baselines | oldpc, 30 [I] | the performance baselines, alone on the quiet machine | inside the ledger's limits | timings with nothing beside them |
| mp | oldpc, 0 [I] | tierf.py mp: the hook of the multiplayer soak; DORMANT | never passes while dormant: listed as not run | nothing yet; with ticket 5448: a pair game of 100 turns whose games stay equal |

**Time:** 11.7 h of the 24 h by this sum `[I]`, which packs the lanes without a gap. The study's own estimate is 14 to 18 h; expect
that, and 6 to 10 h of reserve for a stage that must be repeated. Outside the 24 h: the owner plays the build (D150), and the
GitHub release waits for the owner's OK (D27).

**What is still missing for a real full run (step 2 of 0630 M3):**

| Missing | Where it belongs |
|---|---|
| suites: one command for the suites with the address checker; step 2 of 0630 M3 (a take that starts them all; plans.py refuses the full tier today) | 0630 |
| sweeps: five of the six saves for VP 5.5.x: kit-55.json has the medieval one only (ticket 4610) | 4610 |
| explorers: the choice of charters by unused calls; phase.py plans only the hotfix and intermediate tiers | 0630 |
| mp: the soak tool (ticket 5448); the pair games of D419 wait | 5448 |
| one command that starts all stages in this order: `plans.py` refuses `--tier full` today; the shared stages are the intermediate tier's | 0630 |
| the installer laid on the soak's instance by the take itself (the hi_journey stage's steps 3 to 5 do it); until then by hand | 0630 |

## 3. The failure cases (`d118`)

Every case ends with the patch's popup on the screen. **All six therefore run on oldpc only, one testbed job each, and every job
needs a grant for oldpc (`--grant`, the coordinator's entry); none runs on the workstation.** The program has no option for
another machine.

| Case | Fault | The report must say | In a loaded game | min `[I]` |
|---|---|---|---|---|
| server-missing | VP64's server program is not there | `server-start` / `server-missing` | no | 6 |
| other-dll | the pack was made for another 32-bit DLL | `pack` / `other-dll` | no | 6 |
| renderer-off | VP64Options.ini says ServerRenderer = 0 | `server-start` / `options-renderer-off` | no | 6 |
| composite | shell_composite.dll is not there | `server-start` / `composite-refused` | no | 6 |
| killed | the server's process is ended in a loaded game | `server-death` / any code | yes | 12 |
| hung | the server's process is stopped (suspended) in a loaded game | `server-hung` / any code or `server-no-answer` / any code | yes | 25 |

- The job, `tierf_d118_job.py`, imports `tools/testbed/jobs/release_d125.py` unchanged and adds the three faults it lacks. They are
  made after `vp64helper on`, because `on` writes ServerRenderer = 1 and would undo the first `[C]`. In the hung case the server
  is suspended where release_d125 would end it; a server still there afterwards is ended by process id and start time.
- A case passes only when the game ended by itself, the popup was on the screen, every check of the job is true, the instance was
  put back, and **the report names this fault's own stage and code**. release_d125 alone does not check the last point, so a game
  that ended for another reason would pass it.
- A FAIL goes on to the next case. A box or an error stops the stage: the machine needs a look first. A queued job is cancelled
  after `--queue-min`; a running one never, because it would lose its restore.

## 4. The soak (`soak`)

One huge save (128 x 80, turn 350: `VP55-HUGE_0350-B`, SHA-256 87fbdfec...; headless it loads with VP 5.5.1's
databases, ticket 5459; the client arm has not loaded it yet), two arms one after the other:

- **client**: `perf/profilekit/acceptance.py run`, 30 AI turns on the installed product, one run of the metrics ledger. It does not
  read the patch's logs; the stage does.
- **headless**: `server/run_server.py --load`, 100 turns. Tried as a rehearsal, see below; 7.2 min `[L]`.

It fails on: the game or the server gone, a stall, a missing turn, an error report of the patch, a fight the server let go
(`fightlog.py`), or a LOUD line that is not on the list. A missing record or log is an error, never a pass.

**The logs it reads**: `vpproxy.log`, `server.log` and `render.log` of the game's run folder, and the compositor's `shell_composite.log`,
found by the folder the proxy's log names (`VPSHELL_OUT_DIR=`) and taken only when it says it was loaded into this game's process id
(a later game renames it). Headless: `server.log` and `server-report.txt`.

**The list of allowed LOUD lines** is `tools/hi/phase/tierf_loud_allowed.tsv`: arm, most lines, pattern, reason. An entry without a
reason that names a ticket, or a pattern that matches everything, makes the whole list refused. It holds four entries, all for the
client arm: the bridged frame of ticket 0789; the two halves of a unit readiness lost and made good (4757); and at most five frames
held at a load until the fog is installed (0691).

**Would it have caught the known cases?** (`known-crash-causes.md`; the lines are test cases.) These leave the game running, or did
before it ended, and only a LOUD line tells of them: K8 (a stale unit in the interface's Lua), K58 (an exception in the compositor's
draw detour, in `shell_composite.log` only), K86 (a lost wake-up that the patch repaired), K89 (a refused frame of the model tap),
K90 (a decal texture that is missing). All five fail the soak `[C]` (tests). It cannot see a fault that writes nothing: K1 and K67
end the EXE, which the arm sees as the game's end, and K86 without its repair is a hang, which it sees as a stall.

**Open, for the first client rehearsal:** huge product runs of 2026-11-24 had 121 lines of K8's guard
(`../03-dll-engine-boundary/ui-lua-lock-holds.md` 6.5). They are NOT on the list. If today's build still writes them, the soak fails until
the calls are fixed, or somebody decides on an entry with a count.

**Rehearsal of the headless arm (2026-12-23 07:32 to 07:39 EST, workstation, other work beside it)** `[L]`: `tierf.py soak --rehearsal --arms
headless`, the 0.1b9h2 server and 64-bit DLL, `VP55-HUGE_0350-B`, VP 5.5.1's databases: PASS, turns 350 to 450, 428 s of play (4.28 s a turn
on average, slowest 6.5 s; first twenty turns 3.96, last twenty 5.05), peak working set 262 MB, no Lua error, no LOUD line. `verdict` on its
folder says FAIL, "a rehearsal does not count", as it must. No timing claim: the machine was not quiet.

**Tried on real files (2026-12-23, read only)** `[L]`:

- Two headless runs of 20 turns (5264 `smoke20`, 5459 `F-G`): PASS, no LOUD line at all.
- The logs of ten games of 2026-12-22: 0 to 88 lines on the list per game; what is not on it is the test key of that run (`TEST ONLY`,
  2 lines each) and in one game a live option change (2 lines).
- The 0.1b9 run of ticket 5569 (Large, 10 turns): this corrected the judge twice. acceptance.py polls the turn, so on turns of 5 to
  6 s it takes a picture of every second turn: pictures may now be up to 5 turns apart. And only error reports from the run's own
  time count. That run still ends as an error here, rightly: it was made with `--no-ledger` and its logs are no longer there.

## 5. The multiplayer hook (`mp`)

`tierf_mp.json` says dormant, why, the ticket (5448) and the command it will run. Dormant means exit 9 and "NOT RUN" in the verdict.
There is no mp_soak tool in the repository (searched on every branch, 2026-12-23); `tools/mp/run_pair.py` is the nearest. Ticket 5448
wakes the hook by setting `state` to `active` once its tool has a passing check run. Then the tool's own verdict file decides:
exit 0 without a PASS in it is an error, and a verdict file that is already there refuses the start.

## 6. What the waiting tickets get

- **4610** (kit repairs): five of the six sweep saves do not exist for VP 5.5.x (`tools/hi/kit/kit-55.json` has the medieval Large one only).
- **0601** (increment 3 acceptance): can be re-scoped as a run of this plan.
- **5448** (multiplayer soak): the hook of section 5.
- **0630**: the two "step 2" rows above.

## 7. Not proven

- No failure case, no client arm and no multiplayer run has been made with these stages; only the headless arm has run for real. The faults renderer-off, composite and hung have
  only run against release_d125's test fakes; their stage and code come from `proxy_rt.cpp` and, for composite, from the live run of
  ticket 0721. The minutes of the cases are estimates.
- Which of `server-hung` and `server-no-answer` a suspended server gives is open; both are accepted.
