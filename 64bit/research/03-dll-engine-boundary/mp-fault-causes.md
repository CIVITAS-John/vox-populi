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
| MP10 | divergence | No report from a player; found by 5793 (2026-12-19). A queued move goes on, stops or ends elsewhere on one machine only, after that player selected a settler (or, with the mod Squads, rested the pointer on an enemy) [L: two headless copies of one save, asked and not asked; the settler query shown with the goody query as a stand-in; not seen in a network game] | `save-determinism.md` 2c; `server/evidence/5825/` | Base game (Vox Populi's DLL): four interface queries search through `CvUnit::GeneratePath`, which stores the path in the unit; `SentryAlert` and the squad move read it without asking its age. First variable to differ: `CvUnit::m_kLastPath`. The fight forecast alone, default options: only that record differs, no decision [C, L] | x64 80b1d4bf8, i0 aaf97d865 (2026-12-19, not in a pin): the queries store nothing | `server/evidence/5825/run_5825.sh second` (needs the scratch server of that folder) | none: nothing goes upstream unless asked (D344) | fixed on a branch, waits for a DLL pin batch |
| MP11 | divergence | No report from a player; found by 5820 and 5828 (2026-12-19). A player who joins a running game, or takes a forced resync, counts other cultural influence at the end of that turn than the machines that ran on, and sees other tourism modifiers in the Culture Overview until then (Vox Populi only; Huge T357: -20 % to +21 % for all seven civilizations) [L: one game headless, running against saved and loaded; not seen in a network game] | `save-determinism.md` 2d; `server/evidence/5828/cmp.txt` | Base game (Vox Populi's DLL): the number two civilizations' boredom is compared by was in no save and 0 after every load; written by `CvPlayerCulture::SetBoredomCache` at the end of `CvPlayerCulture::DoTurn`, read by `GetTourismModifierWith`. First variable to differ: `CvPlayerCulture::m_iBoredomCache`; the first one a turn digest can see: `m_aiCulturalInfluenceTimes100`, written by `ChangeInfluenceOnTimes100` in `DoTurn` [C, L] | x64 f141c2df3, i0 f8eb23ae3 (2026-12-19, not in a pin): the value is kept in the save, in the player's own entry of `m_aiLastTurnCulturalIPTTimes100` (always 0 before) | `server/evidence/5828/run_5828.sh first` (the parent: differs) and `second` (the change: equal), headless | none: nothing goes upstream unless asked (D344) | fixed on a branch, waits for a DLL pin batch |
| MP12 | divergence | Not a player report; 5779's live runs (2026-12-19). A player with the patch joins a game whose host runs the base game (no Vox Populi). Up to beta 9: the joiner's game ends with the patch's popup about a save read (K83). With the length guard alone (pin batch 4): both play on, on two different maps, without a word [L, arm S] | `upstream-13894-mp-mods-menu.md` 4.1-4.3; known-crash K83; `server/evidence/5779/`, `server/evidence/5836/` | Stock design: the DLL's GUID in VP is the base game's, so the EXE's own check lets the join through; VP's DLL sends and reads other fields at the end of the host's settings than the base game's. First difference: the map script each side runs [L] | Ticket 5836 (2026-12-19): `CvDllNetInitInfo::Read` answers false at an impossible table length; the proxy (`proxy_join_guard.cpp`) asks the player to leave the room, and ends the game when the host starts it all the same | `server/evidence/5836/test_join_guard_5836.py`, `proxy/tests/join_guard/`; live: `server/evidence/5836/pair5836.py` arm J | none: nothing goes upstream unless asked (D344); the 32-bit game would need its own message | built and run live on two machines (2026-12-19) [L]: popup in the room at each of two joins, the end with exit code 3 before a map when the host starts; an ordinary pair game has none of it. The DLL half waits for the next pin batch; without it the proxy half does nothing. Not seen by the sign: a host whose game mode is 0 to 255 with a zero byte after it [C, arithmetic]; another version or mod set is the setup check's (5436, 5437) |
| MP13 | divergence | No report from a VP64 player; upstream's author saw it in a LAN game (the host stored 20 for 19). A city's Production or Growth, or a unit an AI buys, differs on one machine after its player looked at the top panel or a city banner at a bad moment [L: two headless copies of one save, asked and not asked, the moment made by hand; not seen in a network game here] | `upstream-dll-takes.md` 48; `server/evidence/5826/` | Base game (Vox Populi's DLL): the first `GetNumUnitsSupplied` after the store was emptied fills it, also when a screen asks, and the game goes on with that number. First variable to differ: `CvPlayer::m_iNumUnitsSuppliedCached` (not in the save) | upstream #13917: x64 e388c2f68 + 970a08704, i0 461b72ae7 (2026-12-19, not in a pin): only the game's own update stores | `server/evidence/5826/run_5826.sh force` (needs the scratch server of that folder) | #13917, upstream's own, open | fixed on a branch, waits for a DLL pin batch |
| MP14 | divergence | No report from a VP64 player; upstream's author saw it in a LAN game (2026-12-19: two players each gave an AI gold; each machine knew only its own player's deal). After a human's deal with an AI, the AI likes that player more on the maker's machine only; another machine also keeps the AI's "offering a gift" mark until the AI's next contact round [C; not run here] | `upstream-dll-takes.md` 51; `server/evidence/5854/` | Base game (Vox Populi's DLL): `CvDealAI::DoAcceptedDeal` runs on every machine but writes the AI's memory only under `getActivePlayer() == eFromPlayer`. First variable to differ: `CvDiplomacyAI::m_aiTradeValue` (saved, not in the sync checksum); also `m_abOfferingGift`. VP64 meets it as stock does (the EXE delivers the deal to every machine's server), and VP64 has no sync check at all yet (MP8); a resync or join copies the host's values, forgetting the other players' deals [C] | upstream #13925: x64 280424b54, i0 852665fca (2026-12-19, not in a pin): written on every machine from the deal and the sent values. Side effect in single player: 51.3 | `server/evidence/5854/run_5854.sh splay` (the memory as the maker's machine writes it, pin against take; no network case) | #13925, upstream's own, open | fixed on a branch, waits for a DLL pin batch |
| MP15 | divergence | No report from a player; found by reading (5825) and shown by 5832 (2026-12-20). Who meets it: a multiplayer game with the mod "(4a) Squads for VP" (not on by default; its modinfo allows multiplayer); its option to escort civilians is on by default. A right click of a squad: on the machine of the player who gave it the escort marches linked with the civilian, on every other one the civilian marches alone; a squad ordered anew on the way goes to its old target there; a target taken on the way gives no detour there [L: two headless copies of one save, the second gets only the messages of the first; not seen in a network game] | `save-determinism.md` 2e; `server/evidence/5832/cmp.txt` | Base game (Vox Populi's DLL): `CvUnit::DoSquadMovement` (CvUnit.cpp 15686 at b44ba16e5) is called by the mod's interface alone and works the order out on that machine; the others get one move mission per unit. First variables to differ, at the first turn change: the escort's `CvUnit::m_iX`, `m_iY`, `m_iMoves`, `m_bIsLinked`, `m_iLinkedLeaderID` (written by `CvUnit::LinkUnits`, from `DoSquadPlotAssignments` 15644 and 15656); with a second order `m_iX` (the stored path read by `CvUnit::ComputePath` 30530). All in the sync list | x64 2065dd018 + 62fc8bafa, i0 000118f39 (2026-12-20, not in a pin, not for beta 10): the choices travel as messages (NetMessageExt 1012 to 1014), every machine works the order out. The same fault in the Lua functions LinkUnits, UnlinkUnits, DoGroupMovement and MoveLinkedLeader (no file of Vox Populi calls them): x64 b1c99fa0b + 799b6d396, i0 1137fdf + cad74eb (ticket 5866, 2026-12-20, messages 1015 to 1018; the same pin batch as 5832) | `server/evidence/5832/run_5832.sh first` and `second` (needs the scratch server of that folder) | none: nothing goes upstream unless asked (D344) | fixed on a branch, waits for a DLL pin batch |
| MP16 | divergence | No report from a player; found by 5820, 5828 and 5841 (2026-12-20). A player who joins a running game or takes a forced resync: from the first turn on the units of most players move otherwise on that machine than on those that ran on [L: one game headless, running against saved and loaded, five saves; not seen in a network game; that a joiner meets it is by reading: it loads the host's save] | `save-determinism.md` 2f, cause 1; `server/evidence/5841/cmp.txt` | Base game (Vox Populi's DLL): the danger plots are not in the save and count as built in the present turn after a load, so at its own turn a player finds no units that went out of sight. First variable to differ: `CvDangerPlots::m_iTurnBuilt`, then `m_vanishedUnits` (saved) | x64 569c5c3b9, i0 e8c05f57d (2026-12-20, not in a pin): the state goes into the save, its form unchanged. Takes the difference away in the headless pair | `server/evidence/5841/run_5841.sh second` (needs the probe) | not filed | fixed on a branch; D24 (Tiny, Standard) and the saves both ways with the released DLL passed 2026-12-20, not in a pin |
| MP17 | divergence | As MP16, for workers: in the first turn after a load, workers of AI players (and automated ones) that are one turn from finishing a road spend the turn on it, on the other machines they finish it at once and do something else [L: Standard T206, Huge T357, headless] | `save-determinism.md` 2f, cause 2; `server/evidence/5841/cmp.txt` | Base game (Vox Populi's DLL): the table of which builder has which task, `CvBuilderTaskingAI::m_assignedDirectives`, is in no save and empty after a load; `CvUnit::DoFinishBuildIfSafe` asks it. The same kind of store as MP13's. The table also stayed when a second game was loaded in one process: Huge T350 played one turn and loaded again parts from a fresh load [L, pin e90b3913f; not with the mend]. First variable to differ: that table | x64 67b401516 + 835c47bd8, i0 2a1318c48 (2026-12-20, not in a pin): made anew from the units' missions | as MP16 | not filed | fixed on a branch; D24 (Tiny, Standard) and the saves both ways with the released DLL passed 2026-12-20, not in a pin |
| MP18 | divergence | No report from a player; found by 5841 and 5868 (2026-12-20). A player who joins a running game or takes a forced resync: from the next change of an AI strategy on, the computer players value the wonders differently on that machine, and turns later begin another wonder in the same city [L: one game headless, Standard, T50 loaded against never loaded: other weights at T51, another wonder at T87; not seen in a network game; that a joiner meets it is by reading: it loads the host's save] | `save-determinism.md` 2i; `server/evidence/5868/cause.txt`, `check.txt` | Base game (Vox Populi's DLL): the last flavor values of the wonder AI (`CvFlavorRecipient::m_piLatestFlavorValues` of `CvWonderProductionAI`) are in no save and 0 after a load, while techs, policies and cities save theirs; they are added to the saved weights at every change of a strategy. First variable to differ: those values, then `m_WonderAIWeights` (saved) | x64 7f215d9d0, i0 b4f4d5ec3 (2026-12-20, not in a pin): taken over from the techs at the load, the save unchanged. Takes the difference away in the headless pair | `server/evidence/5868/run_5868.sh look2 five2 check` (needs the probe) | not filed | fixed on a branch; D24 (Tiny, Standard) and the saves both ways with the released DLL passed 2026-12-20, not in a pin |
| MP19 | divergence | No report from a player; found by 5868 and 5871 (2026-12-20). A player who joins a running game or takes a forced resync: on that machine some plots (up to 19 seen) have another closest city than on those that ran on, so the computer players' tactical zones, exposed cities and attack targets differ from the next turn on and their units turns later [L: one game headless, Standard, running against saved and loaded at T206: other tactical maps at T207, other orders at T213; eight other windows equal in play; not seen in a network game; that a joiner meets it is by reading: it loads the host's save] | `save-determinism.md` 2k; `server/evidence/5871/check.txt` | Base game (Vox Populi's DLL): `CvGame::m_cityDistancePlots` decides between cities at the same distance by the plot's owner, is made anew only when a city is founded or lost, and is in no save. First variable to differ: that map, then `m_tacticalMap` (saved). The military statistics (`UpdateMilitaryStats`) were counted anew by a load as well | x64 5992930d6 and 86b8390f8, i0 6c29a4af6 and 5a08a5d29 (2026-12-20, not in a pin): the plot is worked out again when its owner changes; a load keeps the saved statistics; the save unchanged. Takes the difference away in the headless pair | `server/evidence/5871/run_5871.sh long check` (needs the probe) | not filed | fixed on a branch; D24 (Tiny, Standard) and the saves both ways with the released DLL passed 2026-12-20, not in a pin |

Ids MP1-MP19 are this file's own and are never reused. The two other symptoms of fork #16 (missing yield icons, a dead
events button) are not multiplayer-specific (ticket 0921, `modpack-yield-icons-events.md`) and have no row.

## 3. Gaps the table shows (2026-12-10)

- **Live-only guards:** MP1's host-call half, MP3's eleven guards. An `mp_sanity` run (ticket 5433, a two-human game
  that readies in the staging room) would guard MP1's whole path [I]; MP3 needs a case that sends a message without its
  state from one machine of a `run_pair.py` game (not planned in a ticket yet).
- **Open causes:** MP6 (5446), MP7 (no ticket: its evidence would be both machines' `net_message_debug.log` of a stock
  crash, which the reporter has not sent), MP8 (R1).
- **Upstream:** MP3 is the only row with an upstream issue to file; MP7's code is the EXE's.
- **MP10 replaces the candidate of ticket 5793 (2026-12-19, ticket 5825)**, which named the fight forecast with `SentryAlert` as its reader and stood here: a
  combat unit with a move order never reaches `SentryAlert`, so the forecast alone changes only the stored record; the settler suggestions are the query that can part two games.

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
