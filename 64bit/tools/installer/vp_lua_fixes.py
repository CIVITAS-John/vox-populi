"""The installer's table of Vox Populi's own Lua fixes (ticket 0638, the owner's D225; research/03-dll-engine-boundary/
upstream-lua-fixes.md section 7).

    python -I tools/installer/vp_lua_fixes.py --fork <Community-Patch-DLL clone> [--release Release-5.4.8 ...]
                                              [--out tools/installer/vp_lua_fixes.tsv] [--check]

A Vox Populi release lacks fixes that upstream merged after it. Three of them are crash fixes in VP's own Lua (FIXES
below); ticket 5113 adds a speed fix from an open pull request (#13750), taken at its pinned head commit (OPEN_PRS:
the clone must hold the pull request's head ref at that commit); ticket 5116 adds #13748 (the tropical resource band),
taken at its author's commit below the pinned head; ticket 5120 adds #13755 (Lakes.lua's Resources option) and #13756 (the
trade route quest mark of ChooseTradeUnitNewHome.lua), each at its pinned head; ticket 5124 adds two merged fixes by
JohnsterID, #13723 (the production list's advisor icons) and #13706 (the Force Resync button; only for a release that
has the code it fixes, INTRODUCED_BY); ticket 5131 adds #13759 (faster map generation in the two map-generation files,
six commits at the pinned head) and moves #13750 to its merge commit; ticket 5149 adds #13760 (a binary heap for the
path search of the Communitas map script, Communitu_79a.lua, one commit at its pinned head); ticket 5287 adds #13803
(network and hot-seat games show the interface without waiting for the map layout, both LoadScreen.lua files, one
commit at its pinned head, only for a release with #13633's wait, INTRODUCED_BY) and #13805 (the % sign of a building
tooltip's projected yield modifiers, at its pinned head) with the two tooltip commits upstream merged before it on the
same InfoTooltipInclude.lua (#13672, #13735), an exact chain; ticket 5295 adds #13809 (the load menu greys out Load Game
for a save whose mods are not active, and closes its database queries before loading), whose two commits ADD a file to
the game folder's VPUI (GAME_ADDED); ticket 5381 adds #13827, which re-submits #13809 on newer upstream (the same two
commits' bytes and one lint commit), for Release-5.5.1 only (RELEASES_OF; 5.5 keeps #13809's); ticket 5535 adds two
fixes by JohnsterID merged upstream on 2026-12-12, #13840 (Great Prophets without a religion in the Military Overview and
the Squads list) and #13841 (the colours of the plain load screen's progress text, the script's first .xml file, a UI
layout file named in UPSTREAM_UI_XML), for
Release-5.5.1 only (RELEASES_OF); ticket 5575 takes #13759 for Release-5.5.1 too, at its moved head f30d8c82e (its two
later commits for 5.5.1 only, COMMIT_RELEASES; the 5.4.8 and 5.5 rows keep the six commits of abba5fd55). This script reads a clone of upstream (read only: `git rev-parse`, `git show`, `git merge-base`;
a file's bytes only through vp_releases.blob_bytes, which ends the run at a damaged object, ticket 5775) and writes,
for each release tag (--release, repeatable; default RELEASES), the rows the installer needs to put upstream's fixed
files in place of the release's own. Ticket 0917 adds fixes of the patch's own making (vp_own_fixes.OWN_FIXES: exact
edits of one release's file): their `file` rows have `own:<fix id>` as commits and `-` as pull requests, and the fixed
file is the release's file with the edits made (build_installer.py makes it the same way at build time):

    dll   <TAB> release <TAB> major_civs <TAB> sha256                       the release's 32-bit DLLs (22 and 43 majors)
    file  <TAB> release <TAB> mod folder <TAB> path in the mod <TAB> sha256 as installed <TAB> sha256 fixed
          <TAB> size fixed <TAB> commits <TAB> pull requests <TAB> modpack UI copy name or -
    left  <TAB> release <TAB> mod folder <TAB> path in the mod <TAB> why it is not shipped

Rules ("upstream's bytes or nothing", MC ruling on 0638, #9044):
- a fix that is an ancestor of the release tag is in the release already: no row;
- the file is shipped only when the release's file is exactly the file at the first fix's parent and every later fix
  of the same file follows the one before it directly: then upstream's file at the last fix commit is the release's
  file plus those fixes and nothing else; otherwise it is a `left` row (upstream's file carries other changes);
- files outside the four VP mod folders, and the ones in LEFT_OUT, are `left` rows; a fix of the patch's own may also
  change the one game-folder file of vp_own_fixes.GAME_FILES (ticket 5158, the MC's narrow exception #28561: EUI's
  UI_bc1/GameSetup/PopulateUniques.lua; its row's mod folder is UI_bc1, the installer places it under
  <game folder>\\Assets\\DLC; ticket 5476 widens it by EUI's UI_bc1/Options/OptionsMenu.lua), or one of the My Games
  text files of vp_own_fixes.MYGAMES_FILES (ticket 5476: 'VPUI Text/VPUI_tips_en_us.xml', mod folder 'VPUI Text', placed
  under <My Games>\\Text; VP's .gitattributes has `*.xml eol=crlf`, so its installed form is CRLF too);
- ticket 5295 (MC #34915, the same exception widened by one file): an upstream fix may ADD the one game-folder file of
  GAME_ADDED (#13809's and #13827's VPUI/FrontEnd/LoadMenu.lua), only for the releases it names, only where the
  release has no such file (its chain starts from no file: the first commit's parent has none either); its row's mod folder is VPUI and its
  installed hash `-`; the installer places it under <game folder>\\Assets\\DLC only where no file is, and the removal
  deletes it only on the fixed hash. Any other release gets a `left` row;
- ticket 5131 (#13759, the only one in APPLY_ON_TOP): a commit of a pull request in APPLY_ON_TOP that upstream made on a
  file without the earlier fixes of the same file is made on top of them by `git merge-file` (3-way), only when its
  parent's file is the release's or upstream's file at an earlier commit of the chain, and only without a conflict
  (else the table is refused, exit 4); its commit is written `apply:<commit>` (apply_chain, which build_installer.py
  runs the same way). The file is then upstream's commits applied in order with no hand edit, but not one upstream blob.
  Ticket 5575: the FIRST commit of a file's chain may also have been made on another file of the release's own line
  (its parent an ancestor of the release, or the release an ancestor of it): the 3-way merge puts that commit's own
  change on the release's file (#13759's MapmakerUtilities.lua on 5.5.1, whose file adds #13748's squash merge);
Hashes are of the INSTALLED form: VP's .gitattributes has `*.lua eol=crlf` and VP's installer packs a checkout, so the
installed file is the blob with LF turned into CRLF (a blob holding a CR is refused); the same for `*.xml` (ticket 5535:
an upstream fix row may be one of the UI layout files named in UPSTREAM_UI_XML; database XML stays out, MC #36156). `modpack UI copy`: the Modpack
Maker copies an activated mod's InGame.lua, CityView.lua, LeaderHeadRoot.lua, MiniMapPanel.lua and MapGenerator.lua
into the pack's UI\\ folder as well (installer-notes 14.1); InGame.lua gets lines appended there, so it is refused.

The table holds hashes only, never a file of Vox Populi (build_installer.py takes the files from the clone at build
time, checked against these hashes). --check compares with --out and exits 1 when they differ. Exit 0 ok, 1 differs,
2 usage or a clone without the commits, 4 a rule refused the table (a fix file of a kind the installer cannot handle).
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import vp_releases  # noqa: E402
import vp_own_fixes  # noqa: E402  (ticket 0917)

# the releases the committed table covers (ticket 0917: 5.5 for the unit panel's sort; 5.4.8 kept for 0638's rows)
RELEASES = ('Release-5.4.8', 'Release-5.5', 'Release-5.5.1')   # 5.5.1: ticket 5384 (D396)
OWN_PREFIX = 'own:'
# (commit, pull request, what it fixes): upstream VoxPopuliTeam/Vox-Populi (then LoneGazebo/Community-Patch-DLL, D378),
# merged 2026-11-09 and 2026-11-10
FIXES = [
    ('475bd4997dc8abe4052b5242af8f56a98955fdcd', 13463, 'a crash when a game is loaded from inside a game'),
    ('14d16fa3d254171a7e73f2b68bface31057f99ab', 13467,
     'database statements left open, so that a change of mods half-rebuilds the database'),
    ('aa7a29b3825fa5414924e7345721a894b407626f', 13539, 'a crash of ClearHexHighlights on maps wider than 181 plots'),
    # ticket 5113 (D358): taken at the open pull request's head cda254e9; ticket 5131: upstream merged it on 2026-12-02
    # as 96d5e4743 (the head 45fa9620 squashed: the cache is no longer reset in ASP.Create), which #13759 builds on
    ('96d5e4743086f05741654b766489900b02e198e6', 13750,
     'slow map generation: AssignStartingPlots looks each mod up once per map in IsModActive'),
    # ticket 5116 (D358, MC #26832): open pull request #13748, taken at its author's commit 7aa88b73 (the fix with its
    # nil guards); the pull request's head d589ef9c6 (two later upstream commits without the guards) is pinned in
    # OPEN_PRS, so the build refuses when the pull request moves (upstream-lua-fixes.md 12)
    ('7aa88b73964b5eba5c62b53d356c512830fd548a', 13748,
     'the tropical resource band: IsTropical reads the rainfall map option by name, not option 2 (the temperature)'),
    # ticket 5131 (MC #27564): the pull request's head moved to 21cb1c0 (azum4roll), which has 7aa88b73's behaviour
    # again (the nil check back; on a script without a rainfall option later calls read Map.GetCustomOption(-1), which
    # answers nil, the same Normal band [L]); taken at that head: its four later commits, an exact chain
    ('a6208aa358d12740ddd83b1c4ca6d0638a3308b5', 13748, 'the tropical resource band: later commit of the pull request'),
    ('d589ef9c6f206f01999201b69b73a14b08fa2c6c', 13748, 'the tropical resource band: later commit of the pull request'),
    ('ddb8495f3aa96b33ce36b1616a67bc20f62270be', 13748, 'the tropical resource band: later commit of the pull request'),
    ('21cb1c0097552fcde89cfc7795128898d7add5e1', 13748, 'the tropical resource band: the pull request\'s head'),
    # ticket 5120 (D358): two one-line fixes by JohnsterID, open pull requests taken at their heads (one commit each,
    # pinned in OPEN_PRS; upstream-lua-fixes.md 13)
    ('e80ec8a76a8d928e74d131433b586dc18f5dd2a1', 13755,
     'the Lakes map reads its Resources setting from option 4 (Resources), not option 5 (bodies of water)'),
    ('535048bf124e1183d160023d5ba1e3675ff041b6', 13756,
     "the new home list of a trade unit marks a city-state's trade route quest of the active player, not of player 0"),
    # ticket 5124 (D358): two fixes by JohnsterID merged upstream 2026-12-02 (squash commits on upstream master)
    ('37332f26208fd4b5c4c5d9734574a7b799261abe', 13723,
     "the production list shows each row's advisor recommendation icons again (non-EUI)"),
    ('8cbddf877f5c9d289cf8d1559005a06d7c197732', 13706,
     'the Force Resync button is updated at the start of the turn, not from the game-core thread'),
    # ticket 5131 (D358): open pull request #13759 by vaderkos, six commits on upstream master 8cbddf877 (after #13750's
    # merge), each a speed change with unchanged results; its MapmakerUtilities.lua commits are made on top of #13748's
    # fix by a 3-way merge (APPLY_ON_TOP); head pinned in OPEN_PRS (upstream-lua-fixes.md 15)
    ('2711df8175747a9a4f2f89fd81989f4d4d47b3bf', 13759,
     "faster map generation: the natural wonder scan scores each plot's fertility once"),
    ('8e49463904bd698805841be1f76a5f7cf78616f9', 13759,
     'faster map generation: the natural wonder land check stops at the first land plot'),
    ('1f3fbb0bf72a4ac202c661afbd3b457df40b09d3', 13759,
     'faster map generation: plot circles walked without a coroutine'),
    ('3fff10935905ae1e04965ef56bd9e46cf7ce8135', 13759,
     'faster map generation: the city state impact layer checked first in CanPlaceCityStateAt'),
    ('995293a099c5bc5e4f39aa3ebc94c604e223e828', 13759,
     'faster map generation: PlaceSpecificNumberOfResources resumes its plot list scan'),
    ('abba5fd55c56caf6789f9c7b461f0326c9d00432', 13759,
     'faster map generation: map edges checked last in CanBeThisNaturalWonderType'),
    # ticket 5575 (MC 2026-12-14 03:4x EST, after #13863 was closed for it): #13759's two later commits (its head moved
    # abba5fd55 -> f30d8c82e on 2026-12-11), for Release-5.5.1 only (COMMIT_RELEASES; the 5.4.8 and 5.5 rows keep the
    # six commits above); on 5.5.1 its MapmakerUtilities.lua commits are made on 5.5.1's file by apply_chain's one-line
    # case (installer-notes.md 33)
    ('ad957c25c446b8ef15e17e1e684314d1bc6dbe04', 13759,
     'faster map generation: plot circles walked from cached ring offsets'),
    ('f30d8c82e1ce555f812c56b09b47f609636e3e6b', 13759,
     'faster map generation: CanPlaceCityStateAt reuses each plot\'s fertility'),
    # ticket 5149 (D358): open pull request #13760 by vaderkos, one commit on upstream master 8cbddf877; its parent's
    # Communitu_79a.lua is 5.4.8's and 5.5's own file, so the plain rule (upstream-lua-fixes.md 16)
    ('7c07a9a27ba9fdb7177ebd9d6f0b83ef83028987', 13760,
     "faster map generation: the Communitas map's path search takes its next plot from a binary heap"),
    # ticket 5287 (D358): open pull request #13803 by vaderkos, one commit on upstream master 525c91ea3; its parent's two
    # LoadScreen.lua files are Release-5.5's own, so the plain rule; 5.4.8 lacks the wait it removes (INTRODUCED_BY)
    ('e1297faf3f4ca4301be167341e8d7dd2a325a43d', 13803,
     'network and hot-seat games show the interface at once, without waiting for the map layout'),
    # ticket 5287 (D358, MC #34815 option A): open pull request #13805 by azum4roll, one commit on upstream master
    # 525c91ea3, whose InfoTooltipInclude.lua is 5.5's plus two tooltip-only commits merged upstream after 5.5 (#13672 by
    # Hokath, #13735 by azum4roll; their defines and text keys are in 5.5's database): all three taken, an exact chain,
    # so the fixed file is upstream's file at #13805's head; on 5.4.8 the file stays a `left` row (#13467's)
    ('b057c941145438d263bb6869e59a0a7e2454e840', 13672,
     "the unit tooltip's era promotions line names its era"),
    ('e61b7008ae4428eb1d6ba8d096c9d1a347fbc94a', 13735,
     "unit tooltips: the inquisitor's spread reduction and the buildings a unit's purchase needs"),
    ('5aa50b6f689d8ca86590fbb184402caf8de5423a', 13805,
     "the building tooltip's projected yield modifiers show their % sign"),
    # ticket 5295 (D358, MC #34915): open pull request #13809 by JohnsterID, two commits on upstream master 525c91ea3: the
    # first adds the game's own load menu to VPUI unchanged, the second greys out Load Game for a save whose mods are not
    # active (the K52 crash) and closes the queries left open before loading; a file ADDED to the game folder
    # (GAME_ADDED), Release-5.5 only (upstream-lua-fixes.md 19)
    ('c629229e82fce4f59f08226f00247f65e16752f1', 13809, "the game's load menu in VPUI, unchanged"),
    ('5b596238ae2ae6370b9526dabec5ed8c849f7d46', 13809,
     'the load menu greys out Load Game for a save whose mods are not active, and closes its queries before loading'),
    # ticket 5381 (D223, MC #37589): open pull request #13827 by JohnsterID re-submits #13809 (merged upstream after the
    # 5.5.1 tag and reverted by #13821 for luacheck warnings) on upstream master 30c62b947: its first two commits give
    # LoadMenu.lua byte for byte as c629229e8 and 5b596238a do, the third fixes the luacheck warnings (lint only in
    # LoadMenu.lua, one global name in .luacheckrc, LEFT_OUT); taken for Release-5.5.1 only (RELEASES_OF), where it ADDS
    # the file (GAME_ADDED) and so prevents the K52 crash (installer-notes.md 27)
    ('ac4708618a2f3834a45ef8f704a6989ed90c1712', 13827, "the game's load menu in VPUI, unchanged"),
    ('cdc69f1a41873d920b0946cec0052e172a61cd59', 13827,
     'the load menu greys out Load Game for a save whose mods are not active, and closes its queries before loading'),
    ('7151a94ebc7dca65c2cfb286aa404ae72c87ce89', 13827,
     "the load menu's luacheck warnings: unused locals and a parameter dropped, one local declared (no change of what "
     "it does)"),
    # ticket 5535 (D358, MC-B #42261): two fixes by JohnsterID, merged upstream 2026-12-12 as squash commits on master
    # (cbf5f4f75 at 23:59:32Z, then d092acf08 at 23:59:53Z); the parents' files are Release-5.5.1's own (the plain rule);
    # for Release-5.5.1 only (RELEASES_OF; D410: neither is a crash fix) (installer-notes.md 31)
    ('cbf5f4f7556d4eafc95bc44666e14bca0d7e5bd8', 13841,
     "the plain load screen's progress text has the EUI load screen's colours, readable over the empty bar"),
    ('d092acf0873e2b037165e86e6ef8b325c4f29045', 13840,
     'the Military Overview and the Squads list show a Great Prophet whose owner has no religion yet, and the units '
     'after it'),
]
# ticket 5381 (MC #37589): a pull request taken only for these releases; for any other release the table skips it (no
# row of its own). #13827 re-submits #13809 on upstream master after 5.5.1, so a release takes one of the two: 5.5 (and
# 5.4.8, whose row is GAME_ADDED's `left` row) #13809's commits, 5.5.1 #13827's. A pull request not named here applies
# to every release.
# Ticket 5535: #13840 and #13841 for Release-5.5.1 only (D407: later installers are for VP 5.5.1; D410: 5.4.8 takes
# crash fixes only; Release-5.5's files are the same, but no 5.5 installer is built any more).
RELEASES_OF = {13809: ('Release-5.4.8', 'Release-5.5'), 13827: ('Release-5.5.1',),
               13840: ('Release-5.5.1',), 13841: ('Release-5.5.1',)}
# ticket 5575: single commits taken only for these releases (a pull request's later commits for one release while the
# others keep its earlier commits): {commit: releases}; any other commit follows its pull request (RELEASES_OF)
COMMIT_RELEASES = {'ad957c25c446b8ef15e17e1e684314d1bc6dbe04': ('Release-5.5.1',),
                   'f30d8c82e1ce555f812c56b09b47f609636e3e6b': ('Release-5.5.1',)}
# ticket 5131: pull requests whose commits may be made on top of the earlier fixes of the same file when upstream made
# them on a file without those fixes (see apply_chain); any other fix keeps 0638's rule (an exact chain or a `left` row)
APPLY_ON_TOP = (13759,)
APPLY_PREFIX = 'apply:'   # ticket 5131: in the table's commits column, a commit made by a 3-way merge
# ticket 5124: a fix of code that an upstream commit brought in applies only to a release that has that commit; a release
# without it has the older code, which the fix does not change, and keeps its row as before (no row and no `left` row
# for this fix). #13706 changes the resync code of #13379 (6c80fa023, Exe.CanScheduleResync, in Release-5.5); 5.4.8's
# DiploCorner.lua still calls Game.IsExeWantForceResyncAvailable, and its two DiploCorner rows (#13463) must stay
INTRODUCED_BY = {13706: ('6c80fa02382e233566f1b2d00db050bc296310cc', 13379),
                 # ticket 5287: #13803 removes the load screen's wait for the map layout in network and hot-seat games,
                 # which #13633 (d1022016b, in Release-5.5) brought in; 5.4.8's LoadScreen.lua closes at once there
                 13803: ('d1022016bcabbc5a55ab6fcebb37b7b0714a42da', 13633)}
# the pull requests whose fixes the installer's words call crash fixes (ticket 0638); any other is named by PR_WORDS
CRASH_PRS = (13463, 13467, 13539)
# ticket 5113: what a fix that is not a crash fix does, in the installer's words ("fixes for three crashes and ...")
PR_WORDS = {13750: 'slow map generation', 13748: 'misplaced tropical resources',
            13755: "the Lakes map's ignored Resources setting",               # ticket 5120
            13756: 'the trade route quest mark in the new home list',        # ticket 5120
            13723: "the production list's missing advisor icons",           # ticket 5124
            13706: "the multiplayer host's missing Force Resync button",     # ticket 5124
            13759: 'slow map generation',                                    # ticket 5131 (said once with #13750)
            13760: 'slow map generation',                                    # ticket 5149 (said once with #13750)
            13803: 'the missing interface at the start of network and hot-seat games',   # ticket 5287
            13809: 'the crash of a save loaded while its mods are not active',            # ticket 5295
            13827: 'the crash of a save loaded while its mods are not active',            # ticket 5381
            13840: "the Military Overview's and the Squads list's missing units",       # ticket 5535
            13841: "the load screen's unreadable progress text without EUI",            # ticket 5535
            # ticket 5287: the three commits of InfoTooltipInclude.lua, said once
            13672: 'errors in unit and building tooltips', 13735: 'errors in unit and building tooltips',
            13805: 'errors in unit and building tooltips'}
# ticket 5113 (D346: an outside author keeps their name): the author named in the notice beside the pull request
PR_AUTHORS = {13750: 'Alpakinator', 13748: 'Alpakinator', 13755: 'JohnsterID', 13756: 'JohnsterID',
              13723: 'JohnsterID', 13706: 'JohnsterID',   # ticket 5124
              13759: 'vaderkos',   # ticket 5131
              13760: 'vaderkos',   # ticket 5149
              13803: 'vaderkos', 13672: 'Hokath', 13735: 'azum4roll', 13805: 'azum4roll',   # ticket 5287
              13809: 'JohnsterID',   # ticket 5295
              13827: 'JohnsterID',   # ticket 5381
              13840: 'JohnsterID', 13841: 'JohnsterID'}   # ticket 5535
# ticket 5113 (MC #26713): a pull request not merged upstream is taken at a pinned head commit; the clone must hold
# the pull request's head under this ref, fetched with
#   git -C <clone> fetch upstream +refs/pull/<pr>/head:refs/remotes/upstream/pr/<pr>
# and the generator and build_installer.py refuse while the ref is missing or points elsewhere (the pull request
# moved: follow upstream, a new row)
OPEN_PRS = {# ticket 5131: no pin for #13750 any more: merged upstream as 96d5e4743, reached through #13759's head
            # ticket 5116: the head of #13748 (its fix row takes the earlier commit 7aa88b73, see FIXES)
            # ticket 5131: moved to 21cb1c0 (was d589ef9c6), which the rows now take
            13748: ('refs/remotes/upstream/pr/13748', '21cb1c0097552fcde89cfc7795128898d7add5e1'),
            # ticket 5120: the heads of #13755 and #13756 (one commit each, the fix rows' commits)
            13755: ('refs/remotes/upstream/pr/13755', 'e80ec8a76a8d928e74d131433b586dc18f5dd2a1'),
            13756: ('refs/remotes/upstream/pr/13756', '535048bf124e1183d160023d5ba1e3675ff041b6'),
            # ticket 5131: the head of #13759 (its six commits are the fix rows' commits)
            # ticket 5575: moved to f30d8c82e (was abba5fd55, the last of the six commits the 5.4.8 and 5.5 rows take),
            # fetched 2026-12-14 03:4x EST
            13759: ('refs/remotes/upstream/pr/13759', 'f30d8c82e1ce555f812c56b09b47f609636e3e6b'),
            # ticket 5149: the head of #13760 (one commit, the fix row's commit)
            13760: ('refs/remotes/upstream/pr/13760', '7c07a9a27ba9fdb7177ebd9d6f0b83ef83028987'),
            # ticket 5287: the head of #13803 (one commit, the fix row's commit)
            13803: ('refs/remotes/upstream/pr/13803', 'e1297faf3f4ca4301be167341e8d7dd2a325a43d'),
            # ticket 5287: the head of #13805 (one commit, the last of InfoTooltipInclude.lua's chain; #13672 and
            # #13735 are merged upstream, no pin)
            13805: ('refs/remotes/upstream/pr/13805', '5aa50b6f689d8ca86590fbb184402caf8de5423a'),
            # ticket 5295: the head of #13809 (two commits, the fix rows' commits), fetched 2026-12-07 09:4x EST
            13809: ('refs/remotes/upstream/pr/13809', '5b596238ae2ae6370b9526dabec5ed8c849f7d46'),
            # ticket 5381: the head of #13827 (three commits, the fix rows' commits), fetched 2026-12-09 08:5x EST
            13827: ('refs/remotes/upstream/pr/13827', '7151a94ebc7dca65c2cfb286aa404ae72c87ce89')}
# ticket 5384: pull requests of OPEN_PRS that upstream has since merged as ONE squash commit (GitHub's merge_commit_sha,
# read 2026-12-08 15:4x EST): their pinned head commits are never ancestors of a later release, so a release that holds
# the merge commit has the fix already and gets no row (as an ancestor fix gets none). Release-5.5.1 holds all six;
# Release-5.5 holds none. Not #13809: merged as ba471a65e at 20:28Z (after the 5.5.1 tag) and reverted by #13821 at
# 20:29Z, so its merge commit says nothing about a later release.
MERGED_AS = {13748: '7c523f548ecd61ec408bb278700f5b94c29c04fe', 13755: '5c24fd187f44c94edae366515e9994288599d2a3',
             13756: '2790f712fbc93ac24ca5810d42c12c300bf5482e', 13760: 'de942847e1e3a802571ed3eb23bc7ead338e65af',
             13803: 'fd36a340b866fbb5669102768c30f37c8ad37939', 13805: 'eae8c946815da0b2906157562fa625d1fcd6d2bf'}
# ticket 5384 (MC #36791, ticket 5384 (4b)): a pull request left out for a release by the MC's word: every file it
# touches gets a `left` row with this reason for that release, and no fix row. {pr: {release: why}}
# Ticket 5381 (MC #37589): DROPPED[13809]['Release-5.5.1'] (MC #36791: #13809 merged after 5.5.1 and reverted by #13821)
# lifted: 5.5.1 takes #13827, the re-submission (RELEASES_OF).
# Ticket 5575 (MC 2026-12-14): DROPPED[13759]['Release-5.5.1'] (ticket 5384: its MapmakerUtilities.lua commits were made
# on a file 5.5.1 does not have) lifted: apply_chain's one-line case places them on 5.5.1's file (5.5.1's file is their
# parent's plus #13748's squash merge only). 5.5.1 takes #13759 at its head f30d8c82e.
DROPPED = {}
MOD_FOLDERS = ('(1) Community Patch', '(2) Vox Populi', '(3a) VP - EUI Compatibility Files', '(4a) Squads for VP')
LEFT_OUT = {
    'UI_bc1/CityView/CityView.lua': "MC ruling on 0638 (#9044, 2): EUI's own file in the game folder; not loaded while "
                                    "(3a) is on, and the installer writes nothing into the game folder in the mods form",
    # ticket 5131: #13748's head 21cb1c0 also changes this file
    'LuaCATS/Map.d.lua': "ticket 5131: an editor annotation file of upstream's repository (#13748's 21cb1c0 changes "
                         "one comment in it), not part of any mod: nothing to install",
    # ticket 5381: #13827's 7151a94eb adds one global name to it
    '.luacheckrc': "ticket 5381: the luacheck settings of upstream's repository (#13827's 7151a94eb adds one global "
                   "name), not part of any mod: nothing to install",
}
# ticket 5295 (MC #34915, a narrow exception to #9044 (2) beside 5158's #28561): the one game-folder file an upstream
# fix may ADD (Vox Populi's installer puts VPUI into <game folder>\Assets\DLC in both forms; its .Civ5Pkg files load
# the FrontEnd folder, so a LoadMenu.lua there replaces the game's own before any mod is active): path -> the releases
# that get the row; any other release gets a `left` row (GAME_ADDED_LEFT)
# ticket 5381 (MC #37589): Release-5.5.1 too, by #13827
GAME_ADDED = {'VPUI/FrontEnd/LoadMenu.lua': ('Release-5.5', 'Release-5.5.1')}
GAME_ADDED_LEFT = "MC #34915, #37589: added to the game folder for Release-5.5 and Release-5.5.1 only"
ABSENT = '-'   # the installed hash of a GAME_ADDED row: the release has no such file
# Ticket 5535: the .xml files an upstream fix row may replace in a mod folder, by name: a UI context's layout file,
# loaded through the VFS beside its .lua (import="1" in the .modinfo), never a database file (MC #36156, ticket 5372:
# no rows for database XML; upstream-lua-fixes.md 20). VP's .gitattributes has `*.xml eol=crlf` as for `*.lua`
# (Release-5.5.1), so the installed form is the blob with LF turned into CRLF: the .modinfo's md5 of LoadScreen.xml,
# 682F9C79..., is that form's (installer-notes.md 31). A GAME_ADDED file stays .lua.
UPSTREAM_UI_XML = ('(2) Vox Populi/LUA/LoadScreen.xml',)   # #13841
MODPACK_UI = ('CityView.lua', 'LeaderHeadRoot.lua', 'MiniMapPanel.lua', 'MapGenerator.lua')
MODPACK_UI_APPENDED = ('InGame.lua',)
HEADER = ("# Vox Populi's own Lua fixes for the installer (ticket 0638, D225): generated by tools/installer/vp_lua_fixes.py "
          "from a Community-Patch-DLL clone; do not edit by hand\n"
          "# dll\trelease\tmajor_civs\tsha256\n"
          "# file\trelease\tmod folder\tpath in the mod\tsha256 installed\tsha256 fixed\tsize fixed\tcommits\tpull requests"
          "\tmodpack UI copy\n"
          "# (a fix of the patch's own, ticket 0917: commits own:<fix id> of vp_own_fixes.py, pull requests -)\n"
          "# (ticket 5131: a commit apply:<commit> is made on top of the fixes before it by a 3-way merge)\n"
          "# (ticket 5295: sha256 installed - for a file the fixes add to the game folder, GAME_ADDED)\n"
          "# left\trelease\tmod folder or -\tpath\twhy\n")


class Refused(Exception):
    pass


def git(repo, *args, ok=False):
    r = subprocess.run(['git', '-C', str(repo), *args], capture_output=True)
    if r.returncode != 0:
        if ok:
            return None
        raise SystemExit(f'vp_lua_fixes: git {" ".join(args)}: {r.stderr.decode("utf-8", "replace").strip()}')
    return r.stdout.decode('utf-8', 'replace')


def blob(repo, rev, path, ok=False):
    """The bytes of rev:path, checked against the blob's own name (ticket 5775: vp_releases.blob_bytes, which ends the
    run at a damaged object). No such file: None with ok, else the run ends."""
    b = vp_releases.blob_bytes(repo, rev, path)
    if b is None and not ok:
        raise SystemExit(f'vp_lua_fixes: {repo} has no {rev}:{path}')
    return b


def installed(blob: bytes, what: str) -> bytes:
    """The installed (CRLF) form of a .lua (or UPSTREAM_UI_XML .xml) blob."""
    if b'\r' in blob:
        raise Refused(f'{what} holds a CR: its installed form is not known')
    return blob.replace(b'\n', b'\r\n')


def num_words(n: int) -> str:
    return ('no', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine')[n] if n < 10 else str(n)


def fix_words(prs) -> str:
    """Ticket 5113: what upstream's fixes of these pull requests are for, in the installer's words: 'fixes for three
    crashes' (0638's words, unchanged while only CRASH_PRS are in), 'fixes for three crashes and slow map generation',
    'fix for slow map generation'."""
    prs = list(prs)
    n = sum(1 for p in prs if p in CRASH_PRS)
    parts = ([f"{num_words(n)} crash{'es' if n != 1 else ''}"] if n else []) + \
        [PR_WORDS.get(p, f'the change of pull request #{p}') for p in prs if p not in CRASH_PRS]
    parts = list(dict.fromkeys(parts))   # ticket 5131: #13750 and #13759 are both 'slow map generation', said once
    what = parts[0] if len(parts) == 1 else ', '.join(parts[:-1]) + ' and ' + parts[-1]
    return ('fixes' if len(prs) != 1 else 'fix') + ' for ' + what


def only_crash_fixes(prs) -> bool:
    return all(p in CRASH_PRS for p in prs)


def open_pr_refused(repo, prs):
    """Ticket 5113 (MC #26713): None, or why the clone's ref of an open pull request (OPEN_PRS) does not point at the
    pinned head commit."""
    for p in prs:
        if p not in OPEN_PRS:
            continue
        ref, want = OPEN_PRS[p]
        got = git(repo, 'rev-parse', '--verify', '--quiet', ref + '^{commit}', ok=True)
        if got is None:
            return (f'{repo} has no {ref}: fetch it with git -C <clone> fetch upstream '
                    f'+refs/pull/{p}/head:{ref} (pull request #{p} is taken at its head {want[:12]})')
        if got.strip() != want and p in MERGED_AS and is_ancestor(repo, want, got.strip()):
            continue   # ticket 5384: merged upstream since; its head went on after the pin, the pinned commit is in it
        if got.strip() != want:
            return (f'{repo}: {ref} points at {got.strip()[:12]}, not at the pinned head {want[:12]} of pull request '
                    f'#{p}: the pull request moved; the fix table follows upstream (a new row), not this build')
    return None


def is_ancestor(repo, commit, ref) -> bool:
    return subprocess.run(['git', '-C', str(repo), 'merge-base', '--is-ancestor', commit, ref]).returncode == 0


def merge3(ours: bytes, base: bytes, theirs: bytes):
    """Ticket 5131: `git merge-file` of theirs' change (base -> theirs) into ours; the merged bytes, or None on a
    conflict. Run on temporary files; no repository is needed."""
    with tempfile.TemporaryDirectory(prefix='vpfix-merge-') as d:
        paths = []
        for name, b in (('ours', ours), ('base', base), ('theirs', theirs)):
            p = pathlib.Path(d) / name
            p.write_bytes(b)
            paths.append(str(p))
        r = subprocess.run(['git', 'merge-file', '-p', '-q', *paths], capture_output=True)
    if r.returncode != 0:   # > 0 the number of conflicts, < 0 an error
        return None
    return r.stdout


def apply_chain(repo, release, path, chain, rel_b=None):
    """The file `path` of `release` with the fix commits of `chain` made in order: (bytes LF, [bool: made by a 3-way
    merge, per commit], None), or (None, None, why) for a `left` row. Raises Refused for an APPLY_ON_TOP commit that
    cannot be made. `chain` is [(commit, may_apply)].

    0638's rule ("upstream's bytes or nothing"): a commit whose parent's file is the file so far gives upstream's file at
    that commit. Ticket 5131: a commit with may_apply (a pull request in APPLY_ON_TOP; in build_installer, a commit the
    table marks apply:) whose parent's file is not the file so far is made by `git merge-file`, only when its parent's
    file is a state upstream itself had on the way (the release's file or upstream's file at an earlier commit of this
    chain), so that exactly that commit's own change is merged, and only without a conflict. Shared by the generator
    and build_installer.py, so the build makes the same bytes; the table's SHA-256 checks them.

    Ticket 5575 (the one-line case): the FIRST commit of a file's chain, with may_apply, may also have been made on a file
    of the release's own line other than the release's: its parent commit is an ancestor of the release (the release's
    file is the parent's plus upstream's later commits: #13759's MapmakerUtilities.lua on 5.5.1, which adds #13748's
    squash merge), or the release is an ancestor of the commit (the parent's file is the release's plus later commits).
    The 3-way merge (base the parent's file, ours the release's) then adds that commit's own change to the release's file
    and nothing else; a conflict refuses as above. Later commits of the chain follow the 5131 rule (their parent is
    upstream's file at the commit before)."""
    if rel_b is None:
        rel_b = blob(repo, release, path, ok=True)
    if rel_b is None:
        return None, None, f'not in {release}'
    prev, applied, states = rel_b, [], [rel_b]
    for commit, may_apply in chain:
        parent = blob(repo, commit + '^', path, ok=True)
        theirs = blob(repo, commit, path)
        if parent == prev:
            prev = theirs
            applied.append(False)
        elif may_apply:
            # ticket 5575: the one-line case, for the first commit of the chain only
            one_line = (parent is not None and len(states) == 1
                        and (is_ancestor(repo, commit + '^', release) or is_ancestor(repo, release, commit)))
            if parent is None or (parent not in states and not one_line):
                raise Refused(f"{path}: {commit[:9]} was made on a file that is neither {release}'s nor upstream's file "
                              f"at an earlier commit of its chain; it cannot be applied on top of the fixes before it")
            merged = merge3(prev, parent, theirs)
            if merged is None:
                raise Refused(f'{path}: {commit[:9]} does not apply on top of the fixes before it (git merge-file '
                              f'reports a conflict)')
            prev = merged
            applied.append(True)
        else:
            return None, None, (f"upstream's file at {commit[:9]} carries changes made after {release} other than the "
                                f"fix (the file at {commit[:9]}^ is not {release}'s"
                                f"{' plus the fixes before it' if prev is not rel_b else ''})")
        states.append(theirs)
    return prev, applied, None


def split(path):
    for m in MOD_FOLDERS:
        if path.startswith(m + '/'):
            return m, path[len(m) + 1:]
    return None, path


def own_split(path):
    """split() for a fix of the patch's own: also one of the game install's files that vp_own_fixes.GAME_FILES names
    (ticket 5158, MC #28561: EUI's UI_bc1/GameSetup/PopulateUniques.lua, which the installer places under
    <game folder>\\Assets\\DLC, not under MODS); its mod folder is the path's first part."""
    mod, rel = split(path)
    if mod is None and (path in vp_own_fixes.GAME_FILES or path in vp_own_fixes.MYGAMES_FILES):
        # ticket 5476: also one of the My Games text files of vp_own_fixes.MYGAMES_FILES ('VPUI Text', installed into
        # <My Games>\Text)
        return tuple(path.split('/', 1))
    return mod, rel


def own_row(repo, release, fix, upstream_paths) -> str:
    """Ticket 0917: the `file` row of a fix of the patch's own (vp_own_fixes) for its release."""
    path = fix['path']
    mod, rel = own_split(path)
    if mod is None or not (path.endswith('.lua') or path in vp_own_fixes.MYGAMES_FILES):
        raise Refused(f"{path}: an own fix must be a .lua file in one of the four VP mod folders or one of the game "
                      f"folder's files {', '.join(vp_own_fixes.GAME_FILES)} (MC #28561) or one of the My Games text "
                      f"files {', '.join(vp_own_fixes.MYGAMES_FILES)} (ticket 5476)")
    if path in upstream_paths:
        raise Refused(f"{path}: an own fix of a file that upstream's fixes also change is not handled")
    base = rel.rsplit('/', 1)[-1]
    if base in MODPACK_UI_APPENDED:
        raise Refused(f'{path}: the Modpack Maker appends lines to its UI copy; not handled')
    release_b = blob(repo, release, path, ok=True)
    if release_b is None:
        raise Refused(f"{path}: not in {release}, which the own fix {fix['id']} is written for")
    try:
        fixed = vp_own_fixes.apply(fix, release_b)
    except vp_own_fixes.EditRefused as e:
        raise Refused(str(e))
    orig_i, fixed_i = installed(release_b, f'{release}:{path}'), installed(fixed, f"own fix {fix['id']}")
    return '\t'.join(['file', release, mod, rel, hashlib.sha256(orig_i).hexdigest(), hashlib.sha256(fixed_i).hexdigest(),
                      str(len(fixed_i)), OWN_PREFIX + fix['id'], '-', base if base in MODPACK_UI else '-']) + '\n'


def table(repo, release) -> str:
    """The table text for one release tag, or for a list or tuple of them (the rows of each in turn)."""
    if isinstance(release, (list, tuple)):
        return HEADER + ''.join(table(repo, r)[len(HEADER):] for r in release)
    if git(repo, 'rev-parse', '--verify', '--quiet', release + '^{commit}', ok=True) is None:
        raise SystemExit(f'vp_lua_fixes: {repo} has no tag {release}')
    rows = []
    for major, path in vp_releases.DLL_PATHS:
        b = blob(repo, release, path, ok=True)
        if b:
            rows.append(f'dll\t{release}\t{major}\t{hashlib.sha256(b).hexdigest()}\n')
    # every file the fixes touch, in the order of the fixes; a file touched twice keeps the order
    touched = {}
    dropped = {}   # ticket 5384: path -> why (DROPPED)
    for commit, pr, _what in FIXES:
        if git(repo, 'cat-file', '-e', commit + '^{commit}', ok=True) is None:
            raise SystemExit(f'vp_lua_fixes: {repo} lacks the commit {commit} (fetch upstream into the clone'
                             + (f'; pull request #{pr} is open: git -C <clone> fetch upstream '
                                f'+refs/pull/{pr}/head:{OPEN_PRS[pr][0]}' if pr in OPEN_PRS else '') + ')')
        why = open_pr_refused(repo, [pr])   # ticket 5113: an open pull request only at its pinned head
        if why:
            raise SystemExit(f'vp_lua_fixes: {why}')
        if pr in RELEASES_OF and release not in RELEASES_OF[pr]:   # ticket 5381: the other pull request's release
            continue
        if commit in COMMIT_RELEASES and release not in COMMIT_RELEASES[commit]:   # ticket 5575
            continue
        if is_ancestor(repo, commit, release):
            continue
        if pr in MERGED_AS and is_ancestor(repo, MERGED_AS[pr], release):   # ticket 5384: squash-merged upstream
            continue
        if release in DROPPED.get(pr, {}):   # ticket 5384: left out by the MC's word, one left row a file
            for p in git(repo, 'show', '--name-only', '--format=', commit).splitlines():
                if p.strip():
                    dropped.setdefault(p.strip(), DROPPED[pr][release])
            continue
        if pr in INTRODUCED_BY:   # ticket 5124: the release lacks the code this fix changes
            intro = INTRODUCED_BY[pr][0]
            if git(repo, 'cat-file', '-e', intro + '^{commit}', ok=True) is None:
                raise SystemExit(f'vp_lua_fixes: {repo} lacks the commit {intro} (fetch upstream into the clone)')
            if not is_ancestor(repo, intro, release):
                continue
        for p in git(repo, 'show', '--name-only', '--format=', commit).splitlines():
            if p.strip():
                touched.setdefault(p.strip(), []).append((commit, pr))
    for path, chain in touched.items():
        mod, rel = split(path)
        if path in GAME_ADDED:   # ticket 5295
            rows.append(added_row(repo, release, path, chain))
            continue
        if path in LEFT_OUT:
            rows.append(f'left\t{release}\t{mod or "-"}\t{path if mod is None else rel}\t{LEFT_OUT[path]}\n')
            continue
        if mod is None:
            raise Refused(f'{path}: a fix outside the four VP mod folders and not in LEFT_OUT')
        if not (path.endswith('.lua') or path in UPSTREAM_UI_XML):
            raise Refused(f'{path}: only .lua files and the UI layout files of UPSTREAM_UI_XML are handled (their '
                          'installed form is CRLF; no database XML, MC #36156)')
        base = rel.rsplit('/', 1)[-1]
        if base in MODPACK_UI_APPENDED:
            raise Refused(f'{path}: the Modpack Maker appends lines to its UI copy; not handled')
        rel_b = blob(repo, release, path, ok=True)
        prev, applied, why = apply_chain(repo, release, path, [(c, p in APPLY_ON_TOP) for c, p in chain], rel_b)
        if why:
            rows.append(f'left\t{release}\t{mod}\t{rel}\t{why}\n')
            continue
        orig = installed(rel_b, f'{release}:{path}')
        fixed = installed(prev, f'{chain[-1][0]}:{path}')
        ui = base if base in MODPACK_UI else '-'
        rows.append('\t'.join(['file', release, mod, rel, hashlib.sha256(orig).hexdigest(),
                               hashlib.sha256(fixed).hexdigest(), str(len(fixed)),
                               ','.join((APPLY_PREFIX if a else '') + c for (c, _), a in zip(chain, applied)),
                               # ticket 5131: a pull request of several commits is named once
                               ','.join(dict.fromkeys(str(p) for _, p in chain)), ui]) + '\n')
    for path, why in dropped.items():   # ticket 5384
        if path in touched:
            raise Refused(f'{path}: a dropped pull request shares this file with a shipped fix; not handled')
        mod, rel = split(path)
        if mod is None and path in GAME_ADDED:
            mod, rel = path.split('/', 1)
        rows.append(f'left\t{release}\t{mod or "-"}\t{path if mod is None else rel}\t{why}\n')
    for fix in vp_own_fixes.for_release(release):   # ticket 0917
        rows.append(own_row(repo, release, fix, touched))
    return HEADER + ''.join(rows)


def added_row(repo, release, path, chain) -> str:
    """Ticket 5295 (MC #34915): the row of a GAME_ADDED file, whose fixes ADD it: `file` with the installed hash `-`
    for a release GAME_ADDED names, else `left`. The plain rule from no file: the release has none, the first commit's
    parent has none, every later commit's parent is the file at the commit before it; then the fixed file is upstream's
    blob at the last commit. Anything else is refused (exit 4): such a file is not handled."""
    mod, rel = path.split('/', 1)
    if release not in GAME_ADDED[path]:
        return f'left\t{release}\t{mod}\t{rel}\t{GAME_ADDED_LEFT}\n'
    if blob(repo, release, path, ok=True) is not None:
        raise Refused(f'{path}: {release} has this file; a GAME_ADDED fix only adds a file the release does not have')
    if any(p in APPLY_ON_TOP for _c, p in chain):
        raise Refused(f'{path}: a GAME_ADDED fix is taken by the plain rule only')
    prev = None
    for commit, _pr in chain:
        if blob(repo, commit + '^', path, ok=True) != prev:
            raise Refused(f"{path}: upstream's file at {commit[:9]}^ is not the file so far (the chain must start from "
                          f"no file and follow itself)")
        prev = blob(repo, commit, path)
    if not path.endswith('.lua'):
        raise Refused(f'{path}: only .lua files are handled (their installed form is CRLF)')
    fixed = installed(prev, f'{chain[-1][0]}:{path}')
    return '\t'.join(['file', release, mod, rel, ABSENT, hashlib.sha256(fixed).hexdigest(), str(len(fixed)),
                      ','.join(c for c, _ in chain), ','.join(dict.fromkeys(str(p) for _, p in chain)), '-']) + '\n'


def read(path):
    """The table as {'dll': [...], 'file': [...], 'left': [...]} of dicts (build_installer.py reads it so)."""
    out = {'dll': [], 'file': [], 'left': []}
    for ln in pathlib.Path(path).read_text(encoding='utf-8').splitlines():
        if not ln.strip() or ln.startswith('#'):
            continue
        p = ln.split('\t')
        if p[0] == 'dll' and len(p) == 4:
            out['dll'].append({'release': p[1], 'major': int(p[2]), 'sha256': p[3]})
        elif p[0] == 'file' and len(p) == 10:
            own = p[7][len(OWN_PREFIX):] if p[7].startswith(OWN_PREFIX) else None   # ticket 0917
            if (own is None) == (p[8] == '-'):
                raise ValueError(f'{path}: a fix row needs pull requests, an own row (commits own:<id>) none: {ln[:100]!r}')
            cs = p[7].split(',')
            # ticket 5131: 'commits' the plain commits; 'applied' which of them are made by a 3-way merge (apply:)
            applied = [c.startswith(APPLY_PREFIX) for c in cs] if not own else [False]
            out['file'].append({'release': p[1], 'mod': p[2], 'path': p[3], 'sha_installed': p[4], 'sha_fixed': p[5],
                                'size': int(p[6]),
                                'commits': [c[len(APPLY_PREFIX):] if a else c for c, a in zip(cs, applied)],
                                'applied': applied,
                                'prs': [] if own else [int(x) for x in p[8].split(',')],
                                'ui': None if p[9] == '-' else p[9], 'own': own})
        elif p[0] == 'left' and len(p) == 5:
            out['left'].append({'release': p[1], 'mod': p[2], 'path': p[3], 'why': p[4]})
        else:
            raise ValueError(f'{path}: a row not understood: {ln[:100]!r}')
    return out


def latest_release(repo):
    tags = git(repo, 'tag', '-l', 'Release-*').split()
    return sorted(tags, key=vp_releases.version_key)[-1]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--fork', required=True, help='a Community-Patch-DLL clone with the Release-* tags and the fixes')
    ap.add_argument('--release', action='append',
                    help='a release tag, repeatable (default: RELEASES, ' + ', '.join(RELEASES) + ')')
    ap.add_argument('--out', default=str(HERE / 'vp_lua_fixes.tsv'))
    ap.add_argument('--check', action='store_true', help='compare with --out instead of writing it')
    a = ap.parse_args(argv)
    try:
        text = table(a.fork, a.release or list(RELEASES))
    except Refused as e:
        print(f'vp_lua_fixes: REFUSED: {e}')
        return 4
    out = pathlib.Path(a.out)
    n = sum(1 for ln in text.splitlines() if ln.startswith('file\t'))
    if a.check:
        old = out.read_text(encoding='utf-8') if out.is_file() else ''
        if old != text:
            print(f'vp_lua_fixes: {out} differs from the table generated from {a.fork}')
            return 1
        print(f'vp_lua_fixes: {out} up to date ({n} files)')
        return 0
    out.write_text(text, encoding='utf-8', newline='\n')
    print(f'vp_lua_fixes: wrote {out} ({n} files)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
