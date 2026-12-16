# Multiplayer fault causes: the cause list, the evidence rule and the upstream issue form (ticket 5447, epic 5393 T11)

Written 2026-12-10 from 16:27 EST by impl-5447 (account B, branch `task-5447-mp-fault-causes` from main 811cb985c).
Read only: the tracker, the research files named in each row, and git on main. No game, build or test was run.
Design source: `../07-architecture-decisions/architect-2026-12-08-multiplayer-supported-epic.md` sections 5.1 (the three
classes), 5.6 (the fix route) and 6 (T11). Model: `../06-tooling-and-workflows/known-crash-causes.md`. Decisions: D400
(multiplayer fixes taken without a per-fix ask), D401 (base-game bugs fixed on evidence), D402 (upstream issues without
asking, issues only), D95, D283, D388 (outward text), D223 (a known fix goes in before players), D185 (every crash gets
a root cause).

Marks: `[C]` checked by the writer of the line, who names the check; `[L]` seen live in a run recorded in the knowledge
base; `[I]` inferred. A mark copied from another file names that file (e.g. "[L, 0864]") and is not re-checked here.
The checks impl-5447 made itself, 2026-12-10 16:3x EST: `git merge-base --is-ancestor` of each fix commit against the
beta 7 cut `f36bffcc2` and the beta 8 cut `fa640f42e` (the cuts as named in `multiplayer-missing-dlc.md` 4.5 and
`docs/MC-STATE.md`), `git log --grep` on main for the fix commits, and that each named test file and test case exists on
main 811cb985c. These are the `[C]` marks of the "fix commit" and "guard" columns; nothing else in the table is new.

## 1. How to read and keep the table

- **One row per cause**, not per report: two reports of one cause share a row; one report with two causes gets two rows
  (fork #68 gives MP4 and MP7).
- **Class** (note 5.1): **divergence** (the machines' game states differ, or a consequence of that), **session** (join,
  ready, launch, load, resync, reconnect, leave, host change; the staging room and its Lua), **channel** (delay, jitter,
  loss, stalls, slow links). A row whose class is a judgement says `[I]`.
- **Fix commit**: the commit on this repository's main (or the DLL fork's branch and the commit that took it into the
  pins), and the first release cut that holds it.
- **Guard**: the automated case that fails without the fix (a unit or stand-in test, or an `mp_matrix` / `mp_sanity`
  case). "Live only" means no automated case exists: a gap, listed in section 3. A desync fix is proven by the digest
  staying equal over the case that diverged before (note 5.6).
- **Upstream issue**: "none (patch's own code)" for a fault in the patch's own code (no upstream issue is filed for
  those, note 5.6); "none (the EXE's code)" when the faulty code is the EXE's (upstream cannot change it); otherwise the
  issue link once filed by the form of section 5, or "not filed" with what is missing.
- **State**: fixed / mitigated / open; "in <cut>" names the first release cut checked to hold the fix.
- **Adding a row**: a new multiplayer fault (from the tiers' `mp_sanity` and `mp_matrix`, the imperfect-channel campaign
  T9, a player report) gets a row in the same change that records its cause; a base-game fix needs section 4's evidence
  first; the row is updated when the fix, the guard and the upstream issue come.

## 2. The table

| Id | Class | Symptom (as the player sees it) | Evidence | Cause | Fix commit | Guarding test case | Upstream issue | State |
|---|---|---|---|---|---|---|---|---|
| MP1 | session | Fork issue #10 (2026-11-28, VP 5.5 modpack with EUI): in the staging room the Ready check is unavailable, tool tip "another player is using a DLC that is not installed on your computer", for every human including a lone host; loading a multiplayer save the same; the host's Launch Game forces the start and the game then plays [L, 0864 ARM P; the report] | `multiplayer-missing-dlc.md` 1-3, 5 (ARM P reproduces, ARM F fixed), 6; `server/evidence/0864/acceptance.txt`; ticket 0864 | Patch-made: `PreGame.CanReadyLocalPlayer()` only asks the DLL's `canReadyLocalPlayer()`, which is false when `FFILESYSTEM.Exist(map script)` is false; in the server the file system's `Exist` was a generated default answering false for every name, so with a map script set (every multiplayer set-up and load) nobody could ready. Not DLC, not the modpack [C, 0864 source and disassembly read; L, 0864 ARM P] | `3f2f64e90` (main, via merge `84f575214`, 2026-11-28): host call `kRtH_FileExist`, the proxy answers with the EXE's own `FIFileSystem::Exist`; a disk check as fallback. In the beta 7 cut `f36bffcc2` [C] | `server/tests/fileexist/run_fileexist_test.py` (the disk fallback, 18 cases; 46/46 at 0864's hand-back [L, 0864]) [C: exists]. The host-call half: live only (ARM F) | none (patch's own code) | fixed; in beta 7 [C]. The two-instance join of the original report shape not verified: MP6 |
| MP2 | session | Fork issue #10, second part: the host is never offered the Force Resync button during the game [the report; C, 0864 section 4] | `multiplayer-missing-dlc.md` 4, 4.1-4.4 (run r2: button, press, resync, 5 turns, PASSED [L, 5125]); `vp55-patch-side.md` 2.2; ticket 5125; `server/evidence/5125/` | Two causes, both needed for the button: (a) patch-made: the proxy replaced VP 5.5's `Exe` table and answered `Exe.CanScheduleResync()` with `false, "not_implemented"`; (b) VP 5.5's own `DiploCorner.lua` asked from `GameEvents.PlayerDoTurn`, off the UI thread, where VP's own table answers `not_ui_thread` [C, 5125 source read] | (a) `fc72eb196` (main, via merge `cf0e835a3`, 2026-12-02): `proxy/src/proxy_resync.h`, the one EXE data byte VP's own table writes, at a site from the build table checked against its bytes (D228, no code write). In the beta 7 cut [C]. (b) upstream's own pull request #13706, laid by the installer (ticket 5124) | `proxy/tools/test_proxy_rt.py --only-resync` (`rt_tests/resync_unit.cpp`, both EXE layouts; 150/150 at 5125 [L, 5125]) [C: exists]. Planned: `mp_matrix` case (c), Force Resync under slow upload (ticket 5442) | none for (a) (patch's own code); (b) is upstream's own fix | fixed; in beta 7 [C] |
| MP3 | divergence [I: a consequence of one] | No report from a player; found by epic 5300's live run (2026-12-02): a net message whose state is missing on the receiver stops the receiver's game: ArchaeologyChoice with no finished dig (access violation), StageCoup or MoveSpy with no spy of that index, ChangeIdeology with nothing to switch, six league messages with no league of that id [L, 5132 on the pin] | `upstream-dll-takes.md` 8; known-crash K51; ticket 5132; `server/evidence/5132/` | Vox Populi's own code: `CvDllNetMessageHandler::Response*` checks only the player index and trusts the rest; a peer out of step (a desync) or a modded UI can send these without the state. The same code in stock 32-bit VP and in upstream master `8cbddf877` [C, 5132 source read 2026-12-02] | Fork branches `x64-5132-net-message-guards` `83a7804be`, `i0-5132-net-message-guards` `c59d7c541` (each refuses with no effect and one `custommods.log` line); this repository: `f7bc7d851` (via merge `62ea3272e`); into beta 7's pins by `0a119998c` [C: in the beta 7 cut] | Live only: all eleven refused on the fix, five stopped the pin [L, 5132]; no offline case exists (no `Network` table in a headless game) [C, 5132]. Gap (section 3) | not filed. A D402 candidate (Vox Populi's own code, unguarded upstream at 2026-12-02). Before filing: the commit reachable from the fork's `master` or a release tag (not checked here), the form of section 5 | fixed; in beta 7 [C] |
| MP4 | session [I: a lobby of mixed setups] | Fork issue #68 (2026-12-08, 0.1b7h1): from turn 1 of a new network game, Next Turn ends the game with an access violation (read of 0x0 or 0x44) on one machine; the other machine of the lobby never crashes [the report] | `sync-archives-multiplayer.md` 2-5 (3.1, 3.2 from ticket 5380's static read), 6; known-crash K68; tickets 5366, 5380; `server/evidence/5366/` | Patch-made, reached through the EXE's own code: the EXE's received sync-check handler asks the DLL for the object's sync archive and compares by indexing its variable list with the peer's index, no bound; the proxy answered `GetSyncArchive` with a zeroed block (list pointer 0), so the read is at 4 x index [C, 5366 static read of build 4390913]. A machine on the 64-bit path never sends sync checks, so the sender is a peer not on the patch [I, 5366] | `c9502d68d` (main, via merge `424fbce8b`, 2026-12-08, ticket 5367): the four `GetSyncArchive` end the game cleanly (MP5); in the beta 8 cut `fa640f42e`, not in the beta 7 cut [C]. Popup head: `1cc3d6d2e` (ticket 5371) | `proxy/tests/sync_archive/test_sync_archive.py` (a stand-in calls the hooks as the EXE's receive handler does: main 14/50, the fix 50/50 [L, 5367]) [C: exists] | none (patch's own code) | mitigated: the crash is replaced by MP5's stop; in beta 8 [C]; not in 0.1b7h1 |
| MP5 | session | Since 5367: a network game with a player not on the 64-bit patch is ended at the first turn end at which a sync check arrives, with the popup "A player in this multiplayer game is not running the 64-bit patch ..." and the error report (stage `multiplayer`, code `mixed-lobby`) [C, 5367 / 5371 source; not seen live] | `sync-archives-multiplayer.md` 5 (R2), 7; tickets 5367, 5371 | By design until mixed lobbies are refused before the start or made playable: the patch has no real sync archives (MP8), and nothing compares the setups in the staging room yet [C, 5367; I for the staging room: the fingerprint is not built] | `c9502d68d` (the stop), `1cc3d6d2e` (its popup head). Toward a refused start instead: the setup fingerprint (tickets 5436, 5437); toward a playable mixed game: R1 (tickets 5438-5441) | `proxy/tests/sync_archive/test_sync_archive.py`; `proxy/tools/test_vp64helper.py` (the stage's popup lines, 873/873 with ASan at 5371 [L, 5371]) [C: both exist]. Planned: `mp_matrix` case (f), mixed lobby refused (ticket 5443) | none (patch's own code) | open by design: the stop is in beta 8 [C]; the refusal in the staging room is not built |
| MP6 | session [I: the cause is unknown] | Not a player report: two test instances on one machine do not complete a LOCAL NETWORK join: the joiner lists the host's game, then "Error joining multiplayer session."; the joiner's `net_connection_debug.log`: `JoinRoomFailed: Failed to join game after joining lobby. Error Code: 0`; the host logs no attempt. The INTERNET menu joins between the same pair [L, 0864 section 5; 0915 4a] | `multiplayer-missing-dlc.md` 5 (the two-instance part); `multiplayer-host-fog.md` 4a; ticket 0864 | Not established [I]: the TCP link between two peers on one machine, a firewall rule for a new program, or the game's own session port on one machine (0864 section 5). Whether real players on two machines are hit is not known | none | none | not filed (cause unknown; it may be the test layout, not the patch or VP) | open: root cause in ticket 5446 (T10, 4 h timebox); `mp_matrix` case (h), the Local Network menu path (ticket 5443) |
| MP7 | divergence [I] | Fork issue #68, the reporter's stock 32-bit VP (no patch): the same Next Turn path crashed under low memory (Sub2G nearly exhausted) [the report; C for the call chain, 5366's frame mapping] | `sync-archives-multiplayer.md` 3, 3.1, 4 rank 2; known-crash K68 | The EXE's own compare reads past the local player's variable list on an out-of-range variable index in a received player sync check: an EXE bug (no bound). Why the index is out of range is not established; two different DLL builds in one lobby ranked first [I, 5366] | none known | none | none (the EXE's code) | open: no fix known; the setup fingerprint (5436, 5437) would refuse a lobby of two DLL builds before the start [I] |
| MP8 | divergence | No message: with the patch, a game whose machines diverge is never told so; no out-of-sync line, no warning, no heal (stock compares sync checks every turn end) [C, 5366 / 5380; L: the r2 run of 5125 logged the unserved calls] | `sync-archives-multiplayer.md` 2, 3.2, 5 (R1); `multiplayer-missing-dlc.md` 4.4 ("Seen in r2"); `../07-architecture-decisions/design-2026-12-08-mp-real-sync-checks.md` | Patch-made gap: the server does not serve the DLL's four `send*SyncCheck` and the proxy has no real `GetSyncArchive`; the two halves must land together, or all-VP64 games would crash as in MP4 [C, 5366 / 5380] | none yet: R1 (tickets 5438-5441); the turn digest as a test oracle (tickets 5431, 5432) | Planned: `mp_matrix` case (e), forced divergence (ticket 5443); the R1 live case (ticket 5441) | none (patch's own code) | open |
| MP9 | session | Fork issue #16 (2026-11-29, 0.1b5h2, VP 5.5 as a modpack): the host's game ends before the world appears, with the error report `render-fog` (the fog's overlay never arrives), while the other human stays in the game [the report; L, 0915 4a] | `multiplayer-host-fog.md` 1-6; ticket 0915; `server/evidence/0915/acceptance.txt` | Patch-made: while a host waits for the other humans' loads its EXE presents frames that draw nothing; the fog's install wait counted those presents and ended the game after 10 s [L, 0915 4a: waits of 10.2, 6.8 and 7.5 s in three arms] | `dabab88ef` (main, 2026-11-29): the composite counts drawn frames, the wait counts only those, outer bound 30 min. In the beta 7 cut [C] | `server/tests/render/fow/test_fow_scene.py` case `not_drawn_waits` [C: exists in `test_fow_scene.cpp` and the runner] | none (patch's own code) | fixed; in beta 7 [C] |

Ids MP1-MP9 are this file's own and are never reused. The two other symptoms of fork #16 (missing yield icons, a dead
events button) are not multiplayer-specific (ticket 0921, `modpack-yield-icons-events.md`) and have no row.

## 3. Gaps the table shows (2026-12-10)

- **Live-only guards:** MP1's host-call half, MP3's eleven guards. An `mp_sanity` run (ticket 5433, a two-human game
  that readies in the staging room) would guard MP1's whole path [I]; MP3 needs a case that sends a message without its
  state from one machine of a `run_pair.py` game (not planned in a ticket yet).
- **Open causes:** MP6 (5446), MP7 (no ticket: its evidence would be both machines' `net_message_debug.log` of a stock
  crash, which the reporter has not sent), MP8 (R1).
- **Upstream:** MP3 is the only row with an upstream issue to file; MP7's code is the EXE's.

## 4. Evidence before a base-game fix (D401, note 5.6 "P4")

A base-game fix is a change to Vox Populi's own DLL or Lua code, or a work-around for the EXE's own code, made for a
multiplayer fault (a fault in the patch's own code needs no more than D185's root cause). Before such a fix is written,
the row holds one of:

1. **A reproduction in `tools/mp/run_pair.py`**: the command line (instances, `--turns`, `--script`, `--profile`),
   the run folder, and the verdict that shows the fault (an oracle's exit code: 14 for the game's own signs, 16 for the
   stats.db comparison, `tools/mp/README.md`); with the fix the same command passes.
2. **Two digests** (oracle 3, the turn digest in the server, ticket 5431; compared by `tools/mp/digestcmp.py`, ticket
   5432) of the two machines at the first differing turn, **naming the variable** (archive kind, object, variable) **and
   the code that writes it** (file and function in the DLL source at the pin).

No fix on a guess. After the fix: the same reproduction passes, or the digest stays equal over the case that diverged
before; the case becomes the row's guard (an `mp_matrix` case or a unit test); D223: a cause with a known fix is fixed
before a build reaches players. State of the tools on 2026-12-10 [C, tracker]: `run_pair.py` part 1 is done (5429),
part 2 (scripted turns, oracles 1 and 2) has its offline part on main and its live part open (5430); the digest has
its offline part on main (5431, `mp-oracles.md` 1; corrected by lead-5393 at the merge, 2026-12-10 16:4x EST: the worker's
text said "not built", written before 5431 reached main) and its live part open; `digestcmp.py` is not built (5432).
Until both run live, item 1 is the route available. MP3 (2026-12-02) predates the rule: its evidence was a live
reproduction (each message sent through the Lua channel on a test instance), which is the same kind as item 1 [I].

## 5. The upstream issue form (D402; note 5.6 "P5")

**When.** One issue per cause, for a fault in Vox Populi's own code that our fix removes, once the fix is in a released
build. **None for a fault in the patch's own code**, and none for the EXE's code. The fix's link names a commit
reachable from the fork's `master` or a release tag (a commit on a working branch can vanish; `master` changes only by
the release process, D346); check it before filing (`git merge-base --is-ancestor <sha> origin/master` in a clone of the
fork, or the tag's page).

**Text rules.**
- **Issues only (D402):** no pull request, branch, label, close or merge upstream. The issue is opened; nothing else is
  done there.
- **D95:** no internal ticket, decision or row id (no 4-digit ticket numbers, no D-numbers, no MP or K ids), no
  project-internal role or tool name, no test-instance name, no local or repository-internal path, no cherry-pick line.
  The fixing commit's message is read upstream too and follows the same rules.
- **D283:** no quote of the owner.
- **D356:** no detail of how the test copies are set up; "two copies of the game on one machine" is enough.
- **D388:** the text ends, after a blank line, with the AI footer line of `docs/briefs/COMMON.md` rule 34, exactly as
  written there: the general line, since an upstream issue is not one of the fork's own items (rule 34 keeps the MC's
  own line for those only) [I: the rule's wording; the MC confirms when it picks the poster].
- Names of upstream's own files and functions are fine; the Vox Populi version and the fork's public name are fine.

**Template** (the poster fills the angle brackets; nothing else changes):

```
Title: <what the player sees, in which game mode>

**What happens**
<The problem as a player sees it: the screen or message, when it comes, which game mode (network multiplayer, hot seat),
the Vox Populi version.>

**How to reproduce**
1. <step>
2. <step>
Expected: <...>
Actual: <...>

**Cause**
<In plain words: which function of which upstream file does what, and why that fails in this case.>

**Fix**
<What the change does, in one or two sentences.>
Working reference: https://github.com/VoxPopuliTeam/VP64/commit/<full 40-character commit id>

**How it was tested**
<What was run: players, turns, game set-up, the result before and after the fix; anything not tested, named.>

<the AI footer line, as above>
```

**Sample** (MP3's archaeology part, for the shape only; not filed, the commit id a placeholder):

```
Title: Multiplayer: an archaeology choice message with no finished dig crashes the receiving game

**What happens**
In a network game, when a player's machine receives an archaeology choice for a player who has no finished dig
(a machine that is out of step, or a modified interface, can send one), that machine's game crashes. Vox Populi 5.5.

**How to reproduce**
1. Start a network game and found a city.
2. From the Lua console, call Network.SendArchaeologyChoice(Game.GetActivePlayer(), 1) with no archaeologist
   having finished a dig.
Expected: the message is ignored. Actual: the game crashes (access violation).

**Cause**
CvPlayerCulture::DoArchaeologyChoice reads the artifact of the plot returned by GetNextDigCompleteArchaeologist
before it checks the choice; with no finished dig that plot is NULL.

**Fix**
The handler returns without effect, and writes one log line, when there is no finished dig.
Working reference: https://github.com/VoxPopuliTeam/VP64/commit/<full commit id>

**How it was tested**
A game on one machine: the message sent with no finished dig stops the game without the change and is refused
with the change; a 20-turn AI game gives the same result with and without it.

<the AI footer line>
```

## 6. Open decisions (the MC's; not decided here)

- Who posts an upstream issue: the MC, or the fork watcher after the MC's check (note 5.6). The form names neither.
- The fork watcher's line "list upstream's open multiplayer items each loop" goes into its brief, which the MC keeps
  outside this repository.
- Not settled by D402 as recorded in `docs/STANDING-ORDERS.md`: whether answering questions on an issue we filed is
  allowed (D402 says "issues only").

## 7. Not covered

- K55 (fork #40, a non-host in a virtual machine ended by `server-hung`): a frame-ring fault on any 64-bit path, not
  multiplayer-specific (`../06-tooling-and-workflows/known-crash-causes.md`); no row.
- The Modpack Maker (ticket 0879, `multiplayer-missing-dlc.md` 8): it builds a multiplayer modpack but is not a fault of
  a network game; no row.
- Upstream's multiplayer pull requests taken under D358 (e.g. #13803, the interface in network and hot-seat games,
  ticket 5287) are upstream's own fixes; they get a row only if one of our tests shows the fault they fix.
- Hot seat (`upstream-lua-fixes.md` 18.6) and more than two humans: no fault recorded yet.
