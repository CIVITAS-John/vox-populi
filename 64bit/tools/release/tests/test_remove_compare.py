"""Tests of the release live drivers' undo step 'remove', its tree compare (ticket 5571) and their 'final' phase's
verify exit code (ticket 5584): no game, no instance. Both drivers run every test: drv5480.sh (0.1b8h1) and drv5567.sh
(0.1b8h2, which took 5571's phases over in 5581).

    python -I -X utf8 -m unittest discover -s tools/release/tests -p "test_remove_compare.py" -v

The live checks of 0.1b8h1 (5480) and 0.1b8h2 (5567) ran `drv5480.sh <inst> remove` (5567's copy is the same), which ran
server/evidence/0860/drv_0860.sh remove: the installer's removal, a My Games tree compare with no run outputs apart (its
exit code dropped) and `provision.py verify --quick`, whose exit code was the step's. On VP 5.4.8 the player's modpack
is still in place at that point ('mpk back' comes after), the instance's install manifest lists the copy's own, so the
verify failed (rc 1) after a clean removal, while 51 to 58 play outputs went uncounted. These tests run the driver's
remove phase in a scratch copy of the repository: the driver and drv_0860.sh as they are, stubs for the pool, the
harness, the installer run and provision.py (exit codes set by each test), the real treehash.py with its root check
pointed at a scratch folder, and a fake My Games tree built from the three runs' differences
(data/remove_compare_runs.tsv). The work folder line of the driver (W=) is pointed at the scratch folder.
5584: the 'final' phase piped `verify --full` through `tail -3` and exited with its own rc alone, so a failed verify
read as a clean final (5567's acceptance (8) "verify rc 0"); the tests below fake verify's exit code.
"""
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
DRIVERS = {'5480': 'server/evidence/5480/drv5480.sh', '5567': 'server/evidence/5567/drv5567.sh'}
DRV0860 = REPO / 'server' / 'evidence' / '0860' / 'drv_0860.sh'
TREEHASH = REPO / 'research' / '06-tooling-and-workflows' / 'evidence' / '2600' / 'treehash.py'
COMPARE = HERE.parent / 'remove_compare.py'
RUNS = HERE / 'data' / 'remove_compare_runs.tsv'
INST = 't5571-fake'
MG_REL = Path('Documents') / 'My Games' / "Sid Meier's Civilization 5"
CP_REL = Path('install') / 'Assets' / 'DLC' / 'VP_MODPACK' / 'Mods' / '(1) Community Patch'
# files of a My Games folder that a clean install-play-remove leaves as they were
BASE = ['config.ini', 'UserSettings.ini', 'GraphicsSettingsDX11.ini', 'cache\\luaexec.enabled',
        'Saves\\single\\MyOwnGame.Civ5Save', 'Logs\\VP64\\reports\\keep.txt', 'MODS\\readme.txt']
# folders the three runs' copies had before the install (earlier runs made them)
BASE_DIRS = ['Logs\\VP64\\old', 'Logs\\VP64\\run', 'Saves\\single\\auto', 'ModUserData']


def runs():
    out = {}
    for ln in RUNS.read_text(encoding='utf-8').splitlines():
        if ln.startswith('#') or not ln.strip():
            continue
        run, change, kind, path = ln.split('\t')
        out.setdefault(run, []).append((change, kind, path))
    return out


def find_bash():
    for p in (r'C:\Program Files\Git\bin\bash.exe', r'C:\Program Files\Git\usr\bin\bash.exe'):
        if os.path.isfile(p):
            return p
    return shutil.which('bash')


def load_treehash():
    spec = importlib.util.spec_from_file_location('treehash5571', str(TREEHASH))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


STUBS = {
    'tools/harness/pool.py': '''import os, sys
if sys.argv[1:2] == ['list']:
    print('%s %s free' % (os.environ['FAKE5571_INST'], os.environ['FAKE5571_ROOT']))
''',
    'tools/harness/cli.py': '''print('{"running": false}')
''',
    'research/06-tooling-and-workflows/evidence/2600/run_installer.py': '''import os, sys
rc = int(os.environ.get('FAKE5571_REMOVER_RC', '0'))
open(os.environ['FAKE5571_CALLS'], 'a').write('run_installer %s\\n' % ' '.join(sys.argv[1:4]))
print('EXIT %d' % rc)
sys.exit(rc)
''',
    'research/06-tooling-and-workflows/evidence/2600/treehash.py': '''import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('th', os.environ['FAKE5571_TREEHASH'])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
m.ALLOWED = [os.path.normcase(os.path.abspath(os.environ['FAKE5571_ROOT'])) + os.sep]
sys.exit(m.main())
''',
    'tools/instances/provision.py': '''import os, sys
open(os.environ['FAKE5571_CALLS'], 'a').write('provision %s\\n' % ' '.join(sys.argv[1:]))
if 'verify' in sys.argv:
    rc = int(os.environ.get('FAKE5571_VERIFY_RC', '0'))
    print('{\\n "ok": %s,\\n "seconds": 0.1\\n}' % ('true' if rc == 0 else 'false'))
    sys.exit(rc)
print('{\\n "source": "fake"\\n}')
''',
}


@unittest.skipUnless(DRV0860.is_file() and TREEHASH.is_file(), 'the live driver is not in this tree (an export)')
@unittest.skipUnless(find_bash(), 'no bash')
class DriverRemove(unittest.TestCase):
    """drv5480.sh's remove phase on a fake tree: a clean run is rc 0 with the run outputs listed apart; any other
    difference, a failed removal or (where it can run) a failed verify is not. DriverRemove5567 runs drv5567.sh."""
    TICKET = '5480'

    def setUp(self):
        self.rel = DRIVERS[self.TICKET]
        if not (REPO / self.rel).is_file():
            self.skipTest('%s is not in this tree (an export)' % self.rel)
        self.tmp = Path(tempfile.mkdtemp(prefix='t5571-'))
        self.addCleanup(shutil.rmtree, str(self.tmp), True)
        self.repo, self.root, self.work = self.tmp / 'repo', self.tmp / 'inst', self.tmp / 'work'
        drv = (REPO / self.rel).read_text(encoding='utf-8')
        drv, n = re.subn(r'(?m)^W=.*$', 'W=%s' % self.work.as_posix(), drv)
        self.assertEqual(n, 1, 'the driver has one W= line')
        (self.repo / self.rel).parent.mkdir(parents=True)
        (self.repo / self.rel).write_text(drv, encoding='utf-8', newline='\n')
        (self.repo / 'server/evidence/0860').mkdir(parents=True)
        (self.repo / 'server/evidence/0860/drv_0860.sh').write_text(DRV0860.read_text(encoding='utf-8'),
                                                                     encoding='utf-8', newline='\n')
        if COMPARE.is_file():
            (self.repo / 'tools/release').mkdir(parents=True)
            shutil.copy2(str(COMPARE), str(self.repo / 'tools/release/remove_compare.py'))
        for rel, text in STUBS.items():
            p = self.repo / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding='utf-8')
        self.mg = self.root / INST / MG_REL
        (self.root / INST / CP_REL).mkdir(parents=True)
        self.mg.mkdir(parents=True)
        self.calls = self.tmp / 'calls.txt'
        self.calls.write_text('', encoding='utf-8')

    def put(self, rel, text):
        p = self.mg / rel.replace('\\', os.sep)
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding='utf-8')

    def tree(self, vp, run, aside=False):
        """Before: the base files and every file the run changed; listed as the driver's install phase lists it.
        After: the run's changes and additions made."""
        diffs = runs()[run]
        for rel in BASE:
            self.put(rel, 'base ' + rel)
        for rel in BASE_DIRS:
            (self.mg / rel.replace('\\', os.sep)).mkdir(parents=True, exist_ok=True)
        for change, kind, rel in diffs:
            if change == 'CHANGED':
                self.put(rel, 'before ' + rel)
        ev = self.work / ('live%s' % vp) / ('inst-' + INST)
        ev.mkdir(parents=True)
        th = load_treehash()
        th.ALLOWED = [os.path.normcase(str(self.root)) + os.sep]
        with open(ev / 'mg-0-before.tsv', 'w', encoding='utf-8', newline='\n') as f:
            for r in th.listing(str(self.mg)):
                f.write('\t'.join(r) + '\n')
        for change, kind, rel in diffs:
            if kind == 'D':
                (self.mg / rel.rstrip('\\').replace('\\', os.sep)).mkdir(parents=True, exist_ok=True)
            else:
                self.put(rel, 'after ' + rel)
        if aside:                                   # 'mpk in' ran: the copy's own modpack is aside until 'mpk back'
            (self.work / ('live%s' % vp) / ('mpk-aside-' + INST) / 'VP_MODPACK').mkdir(parents=True)
        return len(diffs), ev

    def remove(self, vp, remover_rc=0, verify_rc=0, phase=('remove',)):
        env = dict(os.environ)
        env.update({'VP': str(vp), 'EXE' + self.TICKET: (self.tmp / 'fake-installer.exe').as_posix(),
                    'FAKE5571_INST': INST, 'FAKE5571_ROOT': str(self.root), 'FAKE5571_TREEHASH': str(TREEHASH),
                    'FAKE5571_CALLS': str(self.calls), 'FAKE5571_REMOVER_RC': str(remover_rc),
                    'FAKE5571_VERIFY_RC': str(verify_rc),
                    'PATH': os.path.dirname(sys.executable) + os.pathsep + env.get('PATH', '')})
        p = subprocess.run([find_bash(), self.rel, INST] + list(phase), cwd=str(self.repo),
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        return p.returncode, p.stdout.decode('utf-8', 'replace').replace('\r\n', '\n')

    def verified(self):
        return any(ln.startswith('provision verify ') for ln in self.calls.read_text(encoding='utf-8').splitlines())

    # --- a clean install-play-remove: rc 0, the play's outputs listed apart ---------------------------------------
    def test_clean_551_rc0_outputs_apart(self):
        n, ev = self.tree(551, 'd5480-551')
        rc, out = self.remove(551)
        self.assertEqual(rc, 0, out)
        self.assertIn('IDENTICAL outside the run outputs: 0 difference(s)', out)
        self.assertIn('run outputs listed apart: %d difference(s)' % n, out)
        self.assertTrue(self.verified(), 'the copy\'s own modpack is in place: verify --quick runs')

    def test_clean_548_5567_rc0_with_the_players_modpack_in(self):
        n, ev = self.tree(548, 'd5567-548', aside=True)
        rc, out = self.remove(548, verify_rc=1)      # what verify says while the player's modpack is in place
        self.assertEqual(rc, 0, out)
        self.assertIn('run outputs listed apart: %d difference(s)' % n, out)
        self.assertFalse(self.verified(), 'no verify while the player\'s modpack is in (it belongs after mpk back)')
        self.assertIn("after 'mpk back'", out)

    def test_clean_548_5480_rc0(self):
        n, ev = self.tree(548, 'd5480-548', aside=True)
        rc, out = self.remove(548, verify_rc=1)
        self.assertEqual(rc, 0, out)
        self.assertIn('run outputs listed apart: %d difference(s)' % n, out)

    def test_compare_written_to_the_evidence_folder(self):
        n, ev = self.tree(551, 'd5480-551')
        self.remove(551)
        text = (ev / '3-mg-before-vs-removed.txt').read_text(encoding='utf-8')
        self.assertIn('IDENTICAL outside the run outputs: 0 difference(s)', text)
        for cls in ('game caches', 'game logs', "removal's old logs", 'run logs', 'autosaves', 'mod options'):
            self.assertIn(cls, text)

    # --- any other difference still fails ------------------------------------------------------------------------
    def leftover(self, make, path, count=1):
        n, ev = self.tree(551, 'd5480-551')
        make()
        rc, out = self.remove(551)
        self.assertNotEqual(rc, 0, out)
        self.assertIn('DIFFERENT outside the run outputs: %d difference(s)' % count, out)
        self.assertIn('run outputs listed apart: %d difference(s)' % n, out)
        self.assertRegex(out, r'(?m)^(ADDED|REMOVED|CHANGED) .*%s$' % re.escape(path))

    def test_options_file_left(self):
        self.leftover(lambda: self.put('VP64Options.ini', 'left'), 'VP64Options.ini')

    def test_compositor_log_not_moved(self):
        # the removal moves the compositor's own logs out of Logs (into Logs\VP64\old\<stamp>): one left counts
        self.leftover(lambda: self.put('Logs\\shell_composite.log', 'left'), 'Logs\\shell_composite.log')

    def test_install_record_left(self):
        self.leftover(lambda: self.put('VP64\\install\\record.txt', 'left'), 'VP64\\install\\record.txt', 3)

    def test_config_changed(self):
        self.leftover(lambda: self.put('config.ini', 'changed'), 'config.ini')

    def test_harness_marker_gone(self):
        self.leftover(lambda: os.remove(str(self.mg / 'cache' / 'luaexec.enabled')), 'cache\\luaexec.enabled')

    def test_own_save_gone(self):
        self.leftover(lambda: os.remove(str(self.mg / 'Saves' / 'single' / 'MyOwnGame.Civ5Save')),
                      'Saves\\single\\MyOwnGame.Civ5Save')

    def test_removal_failed(self):
        self.tree(551, 'd5480-551')
        rc, out = self.remove(551, remover_rc=3)
        self.assertNotEqual(rc, 0, out)

    def test_verify_failed_where_it_runs(self):
        self.tree(551, 'd5480-551')
        rc, out = self.remove(551, verify_rc=1)
        self.assertNotEqual(rc, 0, out)

    # --- 'mpk back' (VP 5.4.8): the copy's own DLL recorded, then the verify that remove left to it ----------------
    def mpk_back(self, verify_rc):
        ev = self.work / 'live548' / ('inst-' + INST)
        ev.mkdir(parents=True)
        dlc = self.root / INST / 'install' / 'Assets' / 'DLC'
        own = self.work / 'live548' / ('mpk-aside-' + INST) / 'VP_MODPACK'
        for top, text in ((dlc / 'VP_MODPACK', 'player'), (own, 'own')):
            cp = top / 'Mods' / '(1) Community Patch'
            cp.mkdir(parents=True, exist_ok=True)
            (cp / 'CvGameCore_Expansion2.dll').write_text(text + ' dll', encoding='utf-8')
            (top / 'MPModsPack.Civ5Pkg').write_text(text + ' pkg', encoding='utf-8')
        listtree = ('cd "$1" && find . -type f -print0 | xargs -0 -r sha256sum | sed "s/ \\*/  /" | sort -k2')
        for top, name in ((dlc / 'VP_MODPACK', 'mpk-player.sha'), (own, 'mpk-own.sha')):
            r = subprocess.run([find_bash(), '-c', listtree, 'x', top.as_posix()], stdout=subprocess.PIPE, check=True)
            (ev / name).write_bytes(r.stdout)
        rc, out = self.remove(548, verify_rc=verify_rc, phase=('mpk', 'back'))
        calls = self.calls.read_text(encoding='utf-8')
        return rc, out, calls, dlc

    def test_mpk_back_records_the_own_dll_then_verifies(self):
        rc, out, calls, dlc = self.mpk_back(0)
        self.assertEqual(rc, 0, out)
        self.assertIn("the copy's own modpack back: hashes equal", out)
        self.assertRegex(calls, r'provision set-dll %s --dll .*own-dll[\\/]CvGameCore_Expansion2\.dll\n' % INST)
        self.assertTrue(self.verified(), calls)
        self.assertEqual((dlc / 'VP_MODPACK' / 'Mods' / '(1) Community Patch' / 'CvGameCore_Expansion2.dll')
                         .read_text(encoding='utf-8'), 'own dll')

    def test_mpk_back_verify_fails(self):
        rc, out, calls, dlc = self.mpk_back(1)
        self.assertNotEqual(rc, 0, out)

    # --- 'final' (5584): the rest record put back, then verify --full, whose exit code counts ----------------------
    def final(self, verify_rc):
        dll = self.root / INST / CP_REL / 'CvGameCore_Expansion2.dll'
        dll.write_text('own dll', encoding='utf-8')
        rest = self.work / 'live551' / ('inst-' + INST) / 'rest'
        rest.mkdir(parents=True)
        (rest / 'dll.sha').write_text(hashlib.sha256(dll.read_bytes()).hexdigest() + '\n', encoding='utf-8')
        for f in ('config.ini', 'UserSettings.ini', 'GraphicsSettingsDX11.ini', 'VP64Options.ini'):
            if f == 'VP64Options.ini':
                (rest / (f + '.sha')).write_text('absent\n', encoding='utf-8')
                continue
            self.put(f, 'rest ' + f)
            (rest / f).write_text('rest ' + f, encoding='utf-8')
            (rest / (f + '.sha')).write_text(hashlib.sha256(('rest ' + f).encode()).hexdigest() + '\n',
                                             encoding='utf-8')
        rc, out = self.remove(551, verify_rc=verify_rc, phase=('final',))
        self.assertIn('provision verify %s --full' % INST, self.calls.read_text(encoding='utf-8'))
        self.assertIn('DLL = rest', out)
        return rc, out

    def test_final_verify_ok_rc0(self):
        rc, out = self.final(0)
        self.assertEqual(rc, 0, out)
        self.assertIn('"ok": true', out)

    def test_final_verify_fails(self):
        rc, out = self.final(1)
        self.assertNotEqual(rc, 0, out)
        self.assertIn('verify --full: rc 1', out)


class DriverRemove5567(DriverRemove):
    """The same tests on drv5567.sh (0.1b8h2's driver)."""
    TICKET = '5567'


class Classes(unittest.TestCase):
    """remove_compare.run_output_class on the three runs' paths and on paths that must count."""

    def cls(self):
        sys.path.insert(0, str(HERE.parent))
        try:
            import remove_compare
        finally:
            sys.path.pop(0)
        return remove_compare.run_output_class

    def test_every_difference_of_the_three_runs_is_a_run_output(self):
        f = self.cls()
        for run, diffs in runs().items():
            for change, kind, rel in diffs:
                self.assertIsNotNone(f(rel), '%s: %s' % (run, rel))

    def test_counted(self):
        f = self.cls()
        for rel in ('config.ini', 'VP64Options.ini', 'cache\\luaexec.enabled', 'cache\\other.db',
                    'Logs\\shell_composite.log', 'Logs\\shell_composite.20261213-1200.log',
                    'Logs\\shell_composite.frames.csv', 'Logs\\VP64\\reports\\x.txt', 'Logs\\VP64\\x.log',
                    'Logs\\sub\\x.log', 'VP64\\install\\record.txt', 'VP64\\', 'Saves\\single\\A.Civ5Save',
                    'Saves\\single\\auto\\notes.txt', 'MODS\\(1) Community Patch\\x.lua', 'ModUserData\\x.txt',
                    'Logs\\VP64\\old\\x.txt', 'Logs\\VP64\\run\\x.txt'):
            self.assertIsNone(f(rel), rel)

    def test_case_and_folders(self):
        f = self.cls()
        self.assertEqual(f('CACHE\\civ5coredatabase.db'), 'game caches')
        self.assertEqual(f('Logs\\VP64\\old\\20261213-144658\\'), "removal's old logs")
        self.assertEqual(f('Logs\\VP64\\run\\'), 'run logs')
        self.assertEqual(f('Saves\\single\\auto\\'), 'autosaves')


if __name__ == '__main__':
    unittest.main()
