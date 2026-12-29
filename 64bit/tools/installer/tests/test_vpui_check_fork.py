"""Hermetic tests of ticket 5691 (the follow-up of 5625): vpui_check.py has no default Community-Patch-DLL clone. The
clone comes from --fork, else the setting C5_VP_CLONE; without either the check refuses with one line naming both,
exit 2, also when a complete clone sits where the old default pointed (the clone folder in the home folder's
Documents/GitHub; the home folder is a temporary folder for the test).

    python -I -X utf8 tools/installer/tests/test_vpui_check_fork.py -v

Offline and quick (a few seconds): a synthetic clone (git init, one synthetic Highlights.xml under a Release-* tag) and a
one-row synthetic table, both in the system temporary folder (set TEMP to keep it elsewhere). Nothing of Vox Populi or
of the game is used (D83); nothing outside the temporary folder is read or written.
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
TOOL = INST / 'vpui_check.py'
VER = '9.9.9'            # a release no table row names: the test's own table holds only this row
MARKER = 'SyntheticMarker5691'


def xml(styles: int) -> bytes:
    body = ''.join('  <Style name="S%d"/>\n' % i for i in range(styles - 1))
    return ('<!-- synthetic, ticket 5691 -->\n<Styles>\n%s  <Style name="%s"/>\n</Styles>\n'
            % (body, MARKER)).encode('ascii')


def git(cwd, *args):
    subprocess.run(['git', '-C', str(cwd), '-c', 'user.name=t5691', '-c', 'user.email=t5691@invalid',
                    '-c', 'commit.gpgsign=false', '-c', 'tag.gpgsign=false', *args], check=True, capture_output=True)


def make_clone(path: Path, styles: int):
    (path / 'VPUI' / 'Core').mkdir(parents=True)
    (path / 'VPUI' / 'Core' / 'Highlights.xml').write_bytes(xml(styles))
    git(path.parent, 'init', '-q', str(path))
    git(path, 'add', '-A')
    git(path, 'commit', '-q', '-m', 'synthetic Highlights.xml')
    git(path, 'tag', 'Release-%s' % VER)


class ExplicitFork(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5691-'))
        cls.home = cls.tmp / 'home'
        # a complete clone where the old default pointed, with a count the table disagrees with: were it read, the
        # check would print DIFFERS and exit 1 under --check
        cls.home_clone = cls.home / 'Documents' / 'GitHub' / 'Community-Patch-DLL'
        cls.home_clone.parent.mkdir(parents=True)
        make_clone(cls.home_clone, 4)
        cls.clone = cls.tmp / 'take-clone'      # the take's own, named explicitly: agrees with the table
        make_clone(cls.clone, 3)
        cls.table = cls.tmp / 'vpui_styles.tsv'
        cls.table.write_text('# synthetic, ticket 5691\n%s\t3\t%s\t\n' % (VER, MARKER), encoding='utf-8')
        cls.env = {k: v for k, v in os.environ.items() if k != 'C5_VP_CLONE'}
        cls.env.update(USERPROFILE=str(cls.home), HOME=str(cls.home), HOMEDRIVE='', HOMEPATH='')

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_tool(self, *args, setting=None):
        env = dict(self.env)
        if setting is not None:
            env['C5_VP_CLONE'] = setting
        r = subprocess.run([sys.executable, '-I', '-X', 'utf8', str(TOOL), '--table', str(self.table), *args],
                           capture_output=True, text=True, env=env, cwd=str(self.tmp), timeout=120)
        return r.returncode, r.stdout + r.stderr

    def test_no_fork_named_is_refused_with_a_clone_in_the_home_github_folder(self):
        self.assertTrue((self.home_clone / '.git').is_dir())
        for setting in (None, ''):              # unset, and set but empty
            rc, txt = self.run_tool('--check', setting=setting)
            self.assertEqual(rc, 2, txt)
            refused = [ln for ln in txt.splitlines() if ln.startswith('vpui_check: REFUSED:')]
            self.assertEqual(len(refused), 1, txt)
            self.assertIn('--fork', refused[0])
            self.assertIn('C5_VP_CLONE', refused[0])
            self.assertIn('no default (ticket 5691)', refused[0])
            self.assertNotIn('Release-', txt, 'no clone is read before the refusal')
            self.assertNotIn(str(self.home_clone), txt)

    def test_fork_argument_is_read(self):
        rc, txt = self.run_tool('--fork', str(self.clone), '--check')
        self.assertEqual(rc, 0, txt)
        self.assertIn('Release-%s: 3 highlight styles (table 3)' % VER, txt)
        self.assertIn(': ok', txt)

    def test_setting_is_read(self):
        rc, txt = self.run_tool('--check', setting=str(self.clone))
        self.assertEqual(rc, 0, txt)
        self.assertIn('Release-%s: 3 highlight styles (table 3)' % VER, txt)

    def test_argument_wins_over_setting(self):
        rc, txt = self.run_tool('--fork', str(self.clone), '--check', setting=str(self.home_clone))
        self.assertEqual(rc, 0, txt)          # the setting's clone (4 styles) would differ from the table
        self.assertIn('3 highlight styles (table 3)', txt)
        self.assertNotIn('DIFFERS', txt)

    def test_a_fork_that_is_no_folder_is_refused(self):
        missing = self.tmp / 'no-such-clone'
        rc, txt = self.run_tool('--fork', str(missing), '--check')
        self.assertEqual(rc, 2, txt)
        refused = [ln for ln in txt.splitlines() if ln.startswith('vpui_check: REFUSED:')]
        self.assertEqual(len(refused), 1, txt)
        self.assertIn(str(missing), refused[0])

    def test_file_needs_no_clone(self):
        f = self.tmp / 'Highlights.xml'
        f.write_bytes(xml(5))
        rc, txt = self.run_tool('--file', str(f))
        self.assertEqual(rc, 0, txt)
        self.assertIn('5 highlight styles', txt)

    def test_no_home_based_default_in_the_source(self):
        sys.path.insert(0, str(INST))
        try:
            import vpui_check
        finally:
            sys.path.remove(str(INST))
        self.assertFalse(hasattr(vpui_check, 'VP_CLONE'), 'no module-level default clone (ticket 5691)')
        src = TOOL.read_text(encoding='utf-8')
        self.assertNotIn('Path.home()', src)
        self.assertNotIn('default=str(VP_CLONE)', src)


if __name__ == '__main__':
    unittest.main()
