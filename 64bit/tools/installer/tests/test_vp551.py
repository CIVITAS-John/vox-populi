"""The installer on Vox Populi 5.5.1 (ticket 5384, D396: beta 8 supports VP 5.5.1 only): the version check with the
committed version table and the REAL 32-bit DLLs of Release-5.4.8, Release-5.5 and Release-5.5.1.

    python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests" -- ^
        python -I -X utf8 tools/installer/tests/test_vp551.py [-v]

    C5_VP_CLONE          the Community-Patch-DLL clone (no default since ticket 5625); the tests
                         skip without a clone that holds the tags Release-5.4.8, Release-5.5 and Release-5.5.1
    C5_KEEP_SCRATCH=1    keep the scratch folder (its path is printed) for a failure's logs.

test_vp55.py's form (ticket 0767) one release on: tools/harness/tests/test_installer.py's fixtures (synthetic take_release
work folders, the hidden desktop, silent test-mode runs with install_stub.iss), Vox Populi's DLLs read from the clone at
test time (`git show <tag>:<path>`, read only; only the real bytes have the real hashes; nothing of Vox Populi goes into
the repository or an installer). Every tree is synthetic, under C:/c5-64bit-work/5384/ (removed at the end).

What a beta 8 installer must do: a 5.5.1 build names 5.5.1 and the Release-5.5.1 page; it installs on 5.5.1's 22- and
43-civ DLLs; it refuses Vox Populi 5.5 (both DLLs) with the update link and no save sentence (5.5's saves load on 5.5.1),
and 5.4.8 with the link and the save sentence; the VPUI check of 5096 has a 5.5.1 row (60 styles, WorkerPlanSelected).
The negative control: the same checks against a build made with a version table WITHOUT the 5.5.1 rows
(test_a_table_without_5_5_1_does_not_name_it).
"""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
REPO = INST.parent.parent
sys.path.insert(0, str(REPO / 'tools' / 'harness' / 'tests'))
import test_installer as ti  # noqa: E402
sys.path.insert(0, str(INST))
import vpui_check  # noqa: E402

SCRATCH = Path('C:/c5-64bit-work/5384/tests')
CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625: no default
V548, V55, V551 = 'Release-5.4.8', 'Release-5.5', 'Release-5.5.1'
LINK = ti.LINK + V551
CP = ti.CP
DLL = ti.DLL
DLL43 = '(3b) 43 Civs Community Patch/' + DLL
SAVE_NOTE = ('Games saved under Vox Populi 5.4.8 do not load under Vox Populi 5.5.1 (a change in Vox Populi itself, '
             'not in the patch).')
DLL_SHA = {(V551, 22): '68737006f15cc86f8a5f322f6ca0bbee999162a87837379d2d60d59228645d62',
           (V551, 43): '892d0763de867d10809ff4682272c305103811880cfad9ba8c32a19b0ed528f9'}


def show(tag, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', '%s:%s' % (tag, path)], capture_output=True)
    return r.stdout if r.returncode == 0 else None


def clone_ok():
    if not (CLONE / '.git').exists():
        return False
    r = subprocess.run(['git', '-C', str(CLONE), 'tag', '-l', V548, V55, V551], capture_output=True, text=True)
    return set(r.stdout.split()) == {V548, V55, V551}


HAVE = ti.ISCC.is_file() and ti.CLANG.is_file() and clone_ok()
WHY = 'needs Inno Setup 6.2.2, LLVM clang and a Community-Patch-DLL clone with %s, %s and %s (C5_VP_CLONE)' % (
    V548, V55, V551)


def table_rows(path):
    out = {}
    for ln in Path(path).read_text(encoding='utf-8').splitlines():
        if ln and not ln.startswith('#'):
            h, size, rel, major, link = ln.split('\t')[:5]   # ticket 5493: a sixth column, modinfo
            out[h] = (int(size), rel, int(major), link)
    return out


@unittest.skipUnless(HAVE, WHY)
class VersionCheck551Tests(unittest.TestCase):
    """A 5.5.1 build with the committed version table: what it accepts and what it refuses."""

    @classmethod
    def setUpClass(cls):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        cls.tmp = Path(tempfile.mkdtemp(prefix='vc551-', dir=SCRATCH))
        cls.env = dict(os.environ, C5_QUIETLOCK_DIR=str(cls.tmp / 'locks'), C5_JOB_OWNER='test-5384')
        cls.desk = ti.HiddenDesktop('C5T5384VC')
        cls.n = 0
        cls.dll = {}
        for tag in (V548, V55, V551):
            cls.dll[(tag, 22)] = show(tag, CP + '/' + DLL)
            cls.dll[(tag, 43)] = show(tag, DLL43)
        for k, b in cls.dll.items():
            if not b:
                raise AssertionError('the clone %s has no 32-bit DLL for %s' % (CLONE, k))
        w22 = ti.make_work(cls.tmp / 'w22', 22, cls.dll[(V551, 22)], release=V551)
        w43 = ti.make_work(cls.tmp / 'w43', 43, cls.dll[(V551, 43)], release=V551)
        cls.exe, cls.rec = cls.build('vp551-check', w22, work43=w43)
        # the negative control: a 5.5 build (beta 7's VP) meets a 5.5.1 DLL, once with the committed table and once
        # with the table as it was before 5384 (without the two 5.5.1 rows)
        w55 = ti.make_work(cls.tmp / 'w55', 22, cls.dll[(V55, 22)], release=V55)
        cls.old_table = cls.tmp / 'vp_releases-without-551.tsv'
        cls.old_table.write_text(''.join(ln + '\n' for ln in
                                         (INST / 'vp_releases.tsv').read_text(encoding='utf-8').splitlines()
                                         if '\tRelease-5.5.1\t' not in ln), encoding='utf-8')
        cls.exe55, _ = cls.build('vp55-newtable', w55)
        cls.exe55_old, _ = cls.build('vp55-oldtable', w55, '--version-table', str(cls.old_table), '--test-build')

    @classmethod
    def tearDownClass(cls):
        cls.desk.close()
        if os.environ.get('C5_KEEP_SCRATCH') == '1':
            print('kept: %s' % cls.tmp)
            return
        shutil.rmtree(cls.tmp, ignore_errors=True)

    case = ti.InstallerTests.case
    run_setup = ti.InstallerTests.run_setup

    @classmethod
    def build(cls, name, work, *extra, work43=None):
        out = cls.tmp / ('out-' + name)
        rc, txt = ti.build(work, out, '--release-name', name, '--vp-clone', str(CLONE), *extra, work43=work43,
                           env=cls.env, inc='install_stub.iss')
        if rc != 0:
            raise AssertionError('the %s build failed (exit %d): %s' % (name, rc, txt))
        rec = json.loads((out / 'build-record.json').read_text(encoding='utf-8'))
        return out / rec['exe']['file'], rec

    def test_the_committed_table_names_the_5_5_1_dlls_and_keeps_the_others(self):
        rows = table_rows(INST / 'vp_releases.tsv')
        for (tag, major), b in self.dll.items():
            self.assertEqual(rows.get(ti.sha(b)), (len(b), tag, major, ti.LINK + tag), (tag, major))
        for k, h in DLL_SHA.items():
            self.assertEqual(ti.sha(self.dll[k]), h, k)

    def test_the_build_names_5_5_1_its_link_and_its_vpui_row(self):
        self.assertEqual(self.rec['vp_version'], '5.5.1')
        self.assertEqual(self.rec['vp_link'], LINK)
        self.assertTrue(self.exe.name.endswith('-for-VP5.5.1-TEST.exe'), self.exe.name)
        self.assertEqual(self.rec['version_table'], str(INST / 'vp_releases.tsv'))
        self.assertEqual({k: self.rec['vpui_check'][k] for k in ('styles', 'marker', 'where')},
                         {'styles': 60, 'marker': 'WorkerPlanSelected',
                          'where': 'for example when you open the Worker Planner'})
        blob = show(V551, vpui_check.CLONE_PATH)
        self.assertEqual((vpui_check.count_styles(blob), vpui_check.has_marker(blob, 'WorkerPlanSelected')), (60, True))
        inc = (self.exe.parent / 'payload.iss').read_text(encoding='utf-8')
        self.assertIn('#define P64VPSaveFrom "5.4.8"', inc)

    def test_the_5_5_1_build_carries_the_own_fixes_13827_and_leaves_13759(self):
        """Ticket 5384 (4b): the patch's own Lua changes (0917/0918 UnitPanel.lua, 5158 PopulateUniques.lua) do not drop
        for 5.5.1; every upstream fix is in 5.5.1 already but #13759 (open, cannot be placed on 5.5.1's bytes), a `left`
        row. Ticket 5381 (D223, MC #37589): #13827 (the re-submission of #13809, which 5384 left out as reverted
        upstream) ADDS VPUI/FrontEnd/LoadMenu.lua, the K52 fix; its .luacheckrc change is a `left` row."""
        vf = self.rec['vp_fixes']
        self.assertEqual(vf['release'], V551)
        # ticket 5535: + #13840 and #13841 (JohnsterID); ticket 5575: + #13759 (vaderkos) at its head f30d8c82e
        self.assertEqual(vf['prs'], [13759, 13827, 13840, 13841])
        self.assertEqual([(f['mod'], f['path'], f.get('own')) for f in vf['files']],
                         [('(1) Community Patch', 'Core Files/Overrides/Includes/MapmakerUtilities.lua', None),   # 5575
                          ('(2) Vox Populi', 'Core Files/Overrides/AssignStartingPlots.lua', None),
                          ('VPUI', 'FrontEnd/LoadMenu.lua', None),                                   # ticket 5381
                          ('(2) Vox Populi', 'LUA/LoadScreen.xml', None),                            # ticket 5535
                          ('(2) Vox Populi', 'Core Files/Overrides/MilitaryOverview.lua', None),
                          ('(4a) Squads for VP', 'UI/Squads.lua', None),
                          ('(3a) VP - EUI Compatibility Files', 'LUA/UnitPanel.lua',
                           'unitpanel-sort+unitpanel-actions+seat-unit-grid'),                       # ticket 5767
                          ('UI_bc1', 'GameSetup/PopulateUniques.lua', 'eui-traits-query'),
                          ('(1) Community Patch', 'Core Files/Overrides/TechPanel.lua', 'techpanel-hidden'),   # 5415
                          # ticket 5476 (D411): Highlight Building Bonuses on by default, its warning gone
                          ('(3a) VP - EUI Compatibility Files', 'LUA/CityView.lua',
                           'highlight-bonuses-cityview+eui-courthouse'),                             # ticket 6022
                          ('UI_bc1', 'Options/OptionsMenu.lua', 'highlight-bonuses-options'),
                          ('VPUI Text', 'VPUI_tips_en_us.xml', 'highlight-bonuses-text'),
                          # ticket 5767: the resource icons after a change of the player
                          ('(1) Community Patch', 'Core Files/Overrides/YieldIconManager.lua', 'seat-resource-icons')])
        left ={(f['mod'], f['path']): f['why'] for f in vf['left']}
        # ticket 5575: the two map-generation files are #13759's rows (were its DROPPED `left` rows)
        self.assertEqual(sorted(left), [('-', '.luacheckrc')])
        asp = [f for f in vf['files'] if f['path'] == 'Core Files/Overrides/AssignStartingPlots.lua']
        self.assertEqual([f['commit'] for f in asp], ['f30d8c82e1ce555f812c56b09b47f609636e3e6b'])
        self.assertTrue(self.rec['vp_own_fixes'])
        for f in vf['files']:
            staged = self.exe.parent / 'payload' / 'vpfix' / f['mod'] / Path(f['path'])
            self.assertEqual(ti.sha_file(staged), f['sha_fixed'])
        self.assertTrue((self.exe.parent / 'payload' / 'vpfix' / 'VPUI' / 'FrontEnd' / 'LoadMenu.lua').is_file())
        # a fix adds a game-folder file (LoadMenu.lua): the VPUI warning names it
        inc = (self.exe.parent / 'payload.iss').read_text(encoding='utf-8')
        self.assertIn('#define P64VpFixAddsFile 1', inc)
        self.assertIn('the crash of a save loaded while its mods are not active', inc)
        self.assertIn('the research panel refreshed when it is shown, not while it is hidden', inc)   # ticket 5415
        # ticket 5476: a text file among them: 'files', not 'Lua files', in the page and the notice
        self.assertIn('the tooltip of Highlight Building Bonuses without its crash warning', inc)
        self.assertIn('up to 13 files of Vox Populi 5.5.1', inc)   # ticket 5535: 7 + 3; ticket 5575: + 2; 5767: + 1
        self.assertIn('the resource icons of the new player after observer mode', inc)   # ticket 5767
        self.assertIn("the Courthouse sold and hidden like any other building in EUI''s City View", inc)   # ticket 6022
        self.assertIn('slow map generation', inc)   # ticket 5575: #13759's words in the box
        # ticket 5535: the two fixes named in the box's words, their author in the notice, 'files' (one is .xml)
        self.assertIn("the Military Overview''s and the Squads list''s missing units", inc)
        self.assertIn("the load screen''s unreadable progress text without EUI", inc)
        notice = (self.exe.parent / 'notice.txt').read_text(encoding='utf-8')
        self.assertIn('the following 6 files of Vox', notice.replace('\r\n', ' ').replace('\n', ' '))   # 5575: 4 + 2
        # ticket 5575: #13759's author; its MapmakerUtilities.lua as 5.5.1's file with the commits' changes merged in,
        # its AssignStartingPlots.lua upstream's file at the head
        flat = notice.replace('\r\n', ' ').replace('\n', ' ')
        self.assertIn('(pull request #13759 by vaderkos)', notice)
        self.assertIn("(1) Community Patch\\Core Files\\Overrides\\Includes\\MapmakerUtilities.lua: Vox Populi 5.5.1's "
                      "file with the changes of upstream commits 2711df8175747a9a4f2f89fd81989f4d4d47b3bf", flat)
        self.assertIn('(2) Vox Populi\\Core Files\\Overrides\\AssignStartingPlots.lua: upstream commit '
                      'f30d8c82e1ce555f812c56b09b47f609636e3e6b', flat)
        self.assertIn('(2) Vox Populi\\LUA\\LoadScreen.xml: upstream commit cbf5f4f7556d4eafc95bc44666e14bca0d7e5bd8 '
                      '(pull request #13841 by JohnsterID)', notice)
        self.assertIn('(4a) Squads for VP\\UI\\Squads.lua: upstream commit d092acf0873e2b037165e86e6ef8b325c4f29045 '
                      '(pull request #13840 by JohnsterID)', notice)
        self.assertIn('other than the fixed files named below', notice)
        # ticket 6022: whose change the Courthouse's is
        self.assertIn("(the change of Vox Populi's pull request #13932 by JohnsterID)", notice)
        self.assertNotIn('which leaves what the game shows and does as it was', notice)
        self.assertIn("VPUI Text\\VPUI_tips_en_us.xml: Vox Populi 5.5.1's file (Release-5.5.1) changed by this patch",
                      notice)

    def test_the_vpui_warning_names_load_menu(self):
        """Ticket 5381 (was 5384's test_the_vpui_warning_does_not_name_load_menu): a 5.5.1 install without Vox Populi's
        interface folder: the warning's last sentences name the one file the Lua fixes may add there (#13827's
        LoadMenu.lua), as on 5.5."""
        t = self.case(mods=self.dll[(V551, 22)])
        rc, log = self.run_setup(t)
        self.assertEqual(rc, 0, log[-3000:])
        self.assertIn('replacing the old one. This installer does not change that folder, except that its Lua fixes may '
                      'add one file to it, VPUI\\FrontEnd\\LoadMenu.lua', log)

    def test_5_5_1_installs_both_variants(self):
        for major, variant in ((22, 'std'), (43, 'm43')):
            with self.subTest(major=major):
                t = self.case(mods=self.dll[(V551, major)])
                rc, log = self.run_setup(t)
                self.assertEqual(rc, 0, log[-3000:])
                self.assertEqual(t.record()['variant'], variant)
                self.assertIn('Vox Populi 5.5.1: ', log)

    def test_5_5_refused_with_the_update_link_and_no_save_sentence(self):
        for major, ver in ((22, '5.5'), (43, '5.5 (43 civilizations)')):
            with self.subTest(major=major):
                t = self.case(mods=self.dll[(V55, major)])
                before = ti.sha_file(t.cp_mods / DLL)
                rc, log = self.run_setup(t)
                self.assertEqual(rc, 7, log[-3000:])
                self.assertIn('This patch is for Vox Populi 5.5.1. Your Vox Populi is %s. Install Vox Populi 5.5.1 from '
                              '%s and run this installer again.' % (ver, LINK), log)
                self.assertNotIn('Games saved under', log)
                self.assertIsNone(t.record())
                self.assertFalse((t.mg / 'VP64').exists())
                self.assertEqual(ti.sha_file(t.cp_mods / DLL), before)

    def test_5_4_8_refused_with_the_link_and_the_save_sentence(self):
        for major, ver in ((22, '5.4.8'), (43, '5.4.8 (43 civilizations)')):
            with self.subTest(major=major):
                t = self.case(mods=self.dll[(V548, major)])
                rc, log = self.run_setup(t)
                self.assertEqual(rc, 7, log[-3000:])
                self.assertIn('This patch is for Vox Populi 5.5.1. Your Vox Populi is %s. Install Vox Populi 5.5.1 from '
                              '%s and run this installer again. %s' % (ver, LINK, SAVE_NOTE), log)
                self.assertIsNone(t.record())

    def test_no_vp_names_5_5_1(self):
        t = self.case()
        rc, log = self.run_setup(t)
        self.assertEqual(rc, 7, log[-3000:])
        self.assertIn('This patch is an add-on to Vox Populi 5.5.1: install it from ' + LINK, log)

    def test_a_table_without_5_5_1_does_not_name_it(self):
        """Negative control: the 5.5.1 rows are what lets an installer NAME 5.5.1 (a 5.5.1 build accepts its DLLs by
        the pack's own hashes, rows or not). A 5.5 build meeting a 5.5.1 DLL says "Your Vox Populi is 5.5.1" with the
        committed table, and "not one of a Vox Populi release" with the table before 5384."""
        for exe, want, unwanted in ((self.exe55, 'This patch is for Vox Populi 5.5. Your Vox Populi is 5.5.1. Install '
                                                 'Vox Populi 5.5 from', 'is not one of a Vox Populi release'),
                                    (self.exe55_old, 'Your Vox Populi DLL is not one of a Vox Populi release',
                                     'Your Vox Populi is 5.5.1')):
            with self.subTest(exe=exe.name):
                t = self.case(mods=self.dll[(V551, 22)])
                rc, log = self.run_setup(t, exe=exe)
                self.assertEqual(rc, 7, log[-3000:])
                self.assertIn(want, log)
                self.assertNotIn(unwanted, log)
                self.assertIsNone(t.record())


if __name__ == '__main__':
    unittest.main()
