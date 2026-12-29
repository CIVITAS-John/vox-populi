"""Ticket 5775 (after 5773): the installer's readers of Vox Populi's files stop at a damaged git object. git gives a
damaged blob's bytes out without a word and with exit 0; vp_lua_fixes.py (the fix table), build_installer.py (the files
of <payload>/vpfix) and vpui_check.py (the count of Highlights.xml) take the bytes through vp_releases.blob_bytes, which
hashes them against the blob's own name.

    python -I -X utf8 tools/installer/tests/test_damaged_blob_readers.py [-v]

Offline, a few seconds, nothing is compiled: a synthetic clone (git init) in the system temporary folder. The damage is a
stand-in for subprocess.run that returns one wrong byte of one named file, from `git show` and from `git cat-file
--batch` alike, so a reader that asks git by itself gets the wrong byte in silence. Nothing of Vox Populi (D83)."""
from __future__ import annotations

import contextlib
import hashlib
import io
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import build_installer  # noqa: E402
import vp_lua_fixes  # noqa: E402
import vpui_check  # noqa: E402

REL = 'Release-9.9.9'
CP = '(1) Community Patch'
DLL = CP + '/CvGameCore_Expansion2.dll'
LUA = CP + '/Core Files/Util.lua'
ADDED = 'VPUI/FrontEnd/Added.lua'
XML = vpui_check.CLONE_PATH
ORIG, FIXED = b'-- util\nreturn 1\n', b'-- util\nreturn 2\n'
ADD1, ADD2 = b'-- added\n', b'-- added\n-- and changed\n'


def git(repo, *args):
    r = subprocess.run(['git', '-C', str(repo), '-c', 'user.name=t5775', '-c', 'user.email=t5775@example.invalid',
                        '-c', 'commit.gpgsign=false', '-c', 'tag.gpgsign=false', '-c', 'core.autocrlf=false', *args],
                       capture_output=True, text=True)
    assert r.returncode == 0, f'git {args}: {r.stderr}'
    return r.stdout.strip()


def sha_crlf(b):
    return hashlib.sha256(b.replace(b'\n', b'\r\n')).hexdigest()


@contextlib.contextmanager
def one_wrong_byte(want):
    """The last byte of the file `want` ('<revision>:<path>') comes back wrong from every git command that reads it;
    yields the list of the reads it spoilt."""
    real, hit = subprocess.run, []

    def run(cmd, **kw):
        r = real(cmd, **kw)
        at = {'show': -1, 'cat-file': -2}.get(cmd[3])   # cat-file --batch ends with an LF of its own
        if at and want in (cmd[-1], (kw.get('input') or b'').decode().rstrip('\n')) and r.stdout:
            b = bytearray(r.stdout)
            b[at] ^= 1
            r.stdout = bytes(b)
            hit.append(cmd)
        return r

    with mock.patch.object(subprocess, 'run', run):
        yield hit


class DamagedBlobReaders(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5775-'))
        repo = cls.repo = cls.tmp / 'clone'
        repo.mkdir()
        git(repo, 'init', '-q')

        def commit(msg, files):
            for rel, b in files.items():
                p = repo / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b)
            git(repo, 'add', '-A')
            git(repo, 'commit', '-q', '-m', msg)
            return git(repo, 'rev-parse', 'HEAD')
        commit('release', {DLL: b'fixture DLL', LUA: ORIG, XML: b'<Styles>\n  <Style name="M"/>\n</Styles>\n'})
        git(repo, 'tag', REL)
        cls.fix = commit('the fix', {LUA: FIXED})
        cls.add1 = commit('a file more', {ADDED: ADD1})
        cls.add2 = commit('and its change', {ADDED: ADD2})

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def stops(self, want, call):
        """call() ends with a line naming the file and its blob when the bytes of `want` are damaged."""
        rev, path = want.split(':', 1)
        name = git(self.repo, 'rev-parse', want)
        with self.subTest(want), one_wrong_byte(want) as hit:
            with self.assertRaises(SystemExit) as e:
                call()
            self.assertTrue(hit)
            for part in ('DAMAGED OBJECT', rev, path, name):
                self.assertIn(part, str(e.exception))

    # --------------------------------------------------------------------------------------------- vp_lua_fixes.py

    def table(self, *fixes):
        with mock.patch.multiple(vp_lua_fixes, FIXES=[(c, 91000, 'test fix') for c in fixes], OPEN_PRS={},
                                 GAME_ADDED={ADDED: (REL,)}):
            return vp_lua_fixes.table(self.repo, REL)

    def test_the_fix_table_stops(self):
        row = next(ln for ln in self.table(self.fix).splitlines() if ln.startswith('file')).split('\t')
        self.assertEqual(row[4:6], [sha_crlf(ORIG), sha_crlf(FIXED)])   # undamaged: the table as ever
        for want in (f'{REL}:{DLL}', f'{REL}:{LUA}', f'{self.fix}^:{LUA}', f'{self.fix}:{LUA}'):
            self.stops(want, lambda: self.table(self.fix))

    def test_the_fix_table_stops_at_an_added_file(self):
        row = next(ln for ln in self.table(self.add1, self.add2).splitlines() if ln.startswith('file')).split('\t')
        self.assertEqual(row[4:6], [vp_lua_fixes.ABSENT, sha_crlf(ADD2)])
        for want in (f'{self.add1}:{ADDED}', f'{self.add2}^:{ADDED}', f'{self.add2}:{ADDED}'):
            self.stops(want, lambda: self.table(self.add1, self.add2))

    def test_the_fix_table_stops_at_the_file_of_an_own_fix(self):
        fix = {'id': 'own-5775', 'release': REL, 'path': LUA, 'edits': [('return 1', 'return 3')]}
        row = vp_lua_fixes.own_row(self.repo, REL, fix, {}).split('\t')
        self.assertEqual(row[4:6], [sha_crlf(ORIG), sha_crlf(ORIG.replace(b'1', b'3'))])
        self.stops(f'{REL}:{LUA}', lambda: vp_lua_fixes.own_row(self.repo, REL, fix, {}))

    def test_a_file_that_is_not_there_is_no_damage(self):
        self.assertIsNone(vp_lua_fixes.blob(self.repo, REL, ADDED, ok=True))
        self.assertIsNone(vp_lua_fixes.blob(self.repo, self.add1 + '^', ADDED, ok=True))
        self.assertEqual(vp_lua_fixes.apply_chain(self.repo, REL, ADDED, []), (None, None, f'not in {REL}'))
        with self.assertRaises(SystemExit) as e:
            vp_lua_fixes.blob(self.repo, self.fix, ADDED)
        self.assertIn(f'{self.fix}:{ADDED}', str(e.exception))

    # ------------------------------------------------------------------------------------------ build_installer.py

    def test_the_installer_build_stops(self):
        mod, rel = LUA.split('/', 1)
        row = {'mod': mod, 'path': rel, 'sha_installed': sha_crlf(ORIG), 'sha_fixed': sha_crlf(FIXED), 'ui': None,
               'commits': [self.fix], 'applied': [False], 'prs': [], 'own': None}
        out = self.tmp / 'stage'

        def stage():
            shutil.rmtree(out, ignore_errors=True)
            build_installer.stage_vpfix(out, self.repo, REL, [], [row])
        stage()
        self.assertEqual((out / mod / rel).read_bytes(), FIXED.replace(b'\n', b'\r\n'))
        for want in (f'{REL}:{LUA}', f'{self.fix}:{LUA}'):
            self.stops(want, stage)
            self.assertFalse((out / mod / rel).exists(), want)

    def test_the_installer_build_refuses_a_file_that_is_not_there(self):
        with self.assertRaises(build_installer.Refused) as e:
            build_installer._git_show(self.repo, REL, ADDED)
        self.assertIn(f'{REL}:{ADDED}', str(e.exception))
        self.assertIn('--vp-clone', str(e.exception))

    # ----------------------------------------------------------------------------------------------- vpui_check.py

    def test_the_interface_check_stops(self):
        table = self.tmp / 'styles.tsv'
        table.write_text(f'{REL.partition("-")[2]}\t1\tM\t\n', encoding='utf-8')

        def check():
            with contextlib.redirect_stdout(io.StringIO()):
                return vpui_check.main(['--fork', str(self.repo), '--table', str(table), '--check'])
        self.assertEqual(check(), 0)
        self.stops(f'{REL}:{XML}', check)   # the last byte: count and marker stay right, only the hash tells
        self.assertIsNone(vpui_check.clone_file(self.repo, '1.2.3'))


if __name__ == '__main__':
    unittest.main()
