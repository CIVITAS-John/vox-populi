"""Tests of tools/release/lineage_tests.py (ticket 5577): main's corrected tests onto a cut-on-cut line, and the
installer suites run on the cut. No game, no installer build, no Vox Populi clone: scratch git repositories stand in
for main and for the cut, and stand-in test files for the installer suites.

    python -I -X utf8 -m unittest discover -s tools/release/tests -p "test_lineage_tests.py" -v

The shapes are those of the VP 5.4.8 line at 0.1b8h2 (cut 9253de7e4): the cut holds the two own-fix tests as they were
before 5415 corrected them on main; main holds the corrected ones.
"""
import contextlib
import importlib.util
import io
import json
import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / 'lineage_tests.py'
spec = importlib.util.spec_from_file_location('lineage_tests', TOOL)
lt = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lt)

OWN = 'tools/installer/tests/test_vp_own_fixes.py'
EUI = 'tools/installer/tests/test_vp_own_fixes_eui.py'
OLD = {OWN: "rows = [f for f in table if FIX['id'] in f['own']]\nassert len(rows) == 1\n",
       EUI: "assert releases == ['Release-5.4.8', 'Release-5.5']\n"}
NEW = {OWN: "rows = [f for f in table if FIX['id'] in f['own'] and f['release'] == FIX['release']]\n"
            "assert len(rows) == 1\n",
       EUI: "assert releases == ['Release-5.4.8', 'Release-5.5', 'Release-5.5.1']\n"}
CODE = 'tools/installer/vp_own_fixes.py'


def sh(cwd, *args):
    r = subprocess.run(['git', '-C', str(cwd), *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError(f'git {args}: {r.stderr}')
    return r.stdout.strip()


def make_repo(d: Path, files: dict) -> str:
    d.mkdir(parents=True)
    sh(d, 'init', '-q')
    sh(d, 'config', 'user.name', 'test')
    sh(d, 'config', 'user.email', 'test@example.invalid')
    sh(d, 'config', 'core.autocrlf', 'false')
    for p, t in files.items():
        f = d / p
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(t, encoding='utf-8', newline='\n')
    sh(d, 'add', '-A')
    sh(d, 'commit', '-q', '-m', 'base')
    return sh(d, 'rev-parse', 'HEAD')


def rmtree(d: Path):
    def writable(fn, p, _):   # git's object files are read-only on Windows
        os.chmod(p, stat.S_IWRITE)
        fn(p)
    shutil.rmtree(d, onerror=writable)


def run(*argv):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = lt.main(list(argv))
    return rc, buf.getvalue()


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='t5577-'))
        self.addCleanup(rmtree, self.tmp)
        self.main = self.tmp / 'main'
        make_repo(self.main, {**NEW, CODE: 'ROWS = 3  # main\n'})
        self.cut = self.tmp / 'cut'
        make_repo(self.cut, {**OLD, CODE: 'ROWS = 3  # the cut: 5384 is in\n'})
        self._repo = lt.REPO
        lt.REPO = self.main
        self.addCleanup(setattr, lt, 'REPO', self._repo)


class TestCheck(Base):
    def test_old_tests_on_the_cut_are_named(self):
        rc, out = run('check', '--cut', str(self.cut))
        self.assertEqual(rc, 1, out)
        self.assertIn(f'DIFFERENT   {OWN}', out)
        self.assertIn(f'DIFFERENT   {EUI}', out)
        self.assertIn('RESULT CARRY 2', out)

    def test_same_tests_pass(self):
        for p, t in NEW.items():
            (self.cut / p).write_text(t, encoding='utf-8', newline='\n')
        rc, out = run('check', '--cut', str(self.cut))
        self.assertEqual(rc, 0, out)
        self.assertIn('RESULT SAME', out)

    def test_crlf_checkout_counts_as_same(self):
        for p, t in NEW.items():
            (self.cut / p).write_bytes(t.replace('\n', '\r\n').encode())
        rc, out = run('check', '--cut', str(self.cut))
        self.assertEqual(rc, 0, out)

    def test_missing_file_in_the_cut(self):
        (self.cut / EUI).unlink()
        rc, out = run('check', '--cut', str(self.cut))
        self.assertEqual(rc, 1, out)
        self.assertIn(f'MISSING     {EUI}', out)

    def test_file_not_on_main_is_an_error(self):
        sh(self.main, 'rm', '-q', EUI)
        sh(self.main, 'commit', '-q', '-m', 'drop')
        rc, out = run('check', '--cut', str(self.cut))
        self.assertEqual(rc, 2, out)
        self.assertIn(f'NOT-ON-MAIN {EUI}', out)

    def test_not_a_checkout(self):
        d = self.tmp / 'plain'
        d.mkdir()
        rc, out = run('check', '--cut', str(d))
        self.assertEqual(rc, 2, out)
        self.assertIn('not a git checkout', out)

    def test_unknown_main_rev(self):
        rc, out = run('check', '--cut', str(self.cut), '--main', 'no-such-rev')
        self.assertEqual(rc, 2, out)
        self.assertIn('ERROR', out)

    def test_main_rev_is_used(self):
        old_main = sh(self.main, 'rev-parse', 'HEAD')
        (self.main / OWN).write_text('changed later\n', encoding='utf-8', newline='\n')
        sh(self.main, 'commit', '-q', '-am', 'later')
        for p, t in NEW.items():
            (self.cut / p).write_text(t, encoding='utf-8', newline='\n')
        self.assertEqual(run('check', '--cut', str(self.cut), '--main', old_main)[0], 0)
        self.assertEqual(run('check', '--cut', str(self.cut))[0], 1)


class TestCarry(Base):
    def test_carry_commit_brings_main_tests_only(self):
        before = sh(self.cut, 'rev-parse', 'HEAD')
        rc, out = run('carry', '--cut', str(self.cut), '--commit')
        self.assertEqual(rc, 0, out)
        self.assertIn('RESULT CARRIED 2', out)
        for p, t in NEW.items():
            self.assertEqual((self.cut / p).read_text(encoding='utf-8'), t)
        changed = sh(self.cut, 'diff', '--name-only', before, 'HEAD').splitlines()
        self.assertEqual(sorted(changed), sorted([OWN, EUI]))   # the code (CODE) is not touched
        self.assertEqual((self.cut / CODE).read_text(encoding='utf-8'), 'ROWS = 3  # the cut: 5384 is in\n')
        self.assertEqual(sh(self.cut, 'status', '--porcelain'), '')
        self.assertIn('ticket 5577', sh(self.cut, 'log', '-1', '--format=%s'))
        self.assertEqual(run('check', '--cut', str(self.cut))[0], 0)

    def test_carry_without_commit_stages(self):
        before = sh(self.cut, 'rev-parse', 'HEAD')
        rc, out = run('carry', '--cut', str(self.cut))
        self.assertEqual(rc, 0, out)
        self.assertIn('STAGED', out)
        self.assertEqual(sh(self.cut, 'rev-parse', 'HEAD'), before)
        self.assertEqual(sorted(sh(self.cut, 'diff', '--cached', '--name-only').splitlines()), sorted([OWN, EUI]))

    def test_nothing_to_carry_makes_no_commit(self):
        run('carry', '--cut', str(self.cut), '--commit')
        head = sh(self.cut, 'rev-parse', 'HEAD')
        rc, out = run('carry', '--cut', str(self.cut), '--commit')
        self.assertEqual(rc, 0, out)
        self.assertIn('NOTHING TO CARRY', out)
        self.assertEqual(sh(self.cut, 'rev-parse', 'HEAD'), head)

    def test_dirty_cut_is_refused_and_left_alone(self):
        (self.cut / CODE).write_text('edited\n', encoding='utf-8', newline='\n')
        head = sh(self.cut, 'rev-parse', 'HEAD')
        rc, out = run('carry', '--cut', str(self.cut), '--commit')
        self.assertEqual(rc, 2, out)
        self.assertIn('not clean', out)
        self.assertEqual((self.cut / OWN).read_text(encoding='utf-8'), OLD[OWN])
        self.assertEqual(sh(self.cut, 'rev-parse', 'HEAD'), head)

    def test_file_not_on_main_refuses_whole_carry(self):
        sh(self.main, 'rm', '-q', EUI)
        sh(self.main, 'commit', '-q', '-m', 'drop')
        rc, out = run('carry', '--cut', str(self.cut), '--commit')
        self.assertEqual(rc, 2, out)
        self.assertEqual((self.cut / OWN).read_text(encoding='utf-8'), OLD[OWN])   # nothing half-carried
        self.assertEqual(sh(self.cut, 'status', '--porcelain'), '')


PASS = 'import sys; print("Ran 1 test"); print("OK"); sys.exit(0)\n'
FAIL = 'import sys; print("Ran 1 test"); print("FAILED (failures=1)"); sys.exit(1)\n'
TABLE = ('import os, sys\n'
         'ok = "--check" in sys.argv and os.environ.get("C5_VP_CLONE") == sys.argv[sys.argv.index("--fork") + 1]\n'
         'print("vp_lua_fixes: up to date" if ok else "vp_lua_fixes: bad call"); sys.exit(0 if ok else 3)\n')


class TestSuites(Base):
    def setUp(self):
        super().setUp()
        self.clone = self.tmp / 'vpclone'
        self.clone.mkdir()
        self.out = self.tmp / 'out'
        self.put('test_vp_own_fixes', PASS)       # the stand-in texts of the carry tests are not runnable
        self.put('test_vp_own_fixes_eui', PASS)

    def put(self, name, text):
        f = self.cut / 'tools' / 'installer' / 'tests' / f'{name}.py'
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text, encoding='utf-8')

    def suites(self, *extra):
        return run('suites', '--cut', str(self.cut), '--vp-clone', str(self.clone), '--out', str(self.out),
                   '--no-quietlock', *extra)

    def test_failing_suite_fails_the_check(self):
        # the shape of the 5.4.8 cut at 0.1b8h2: test_vp_own_fixes fails, the rest pass, two files absent
        self.put('test_vp_own_fixes', FAIL)
        for t in ('test_vp_own_fixes_actions', 'test_vp_own_fixes_eui', 'test_vpfix_build', 'test_vp551',
                  'test_vp55', 'test_vpfix', 'test_vpui'):
            self.put(t, PASS)
        rc, out = self.suites('--skip-table')
        self.assertEqual(rc, 1, out)
        self.assertIn('SUITE test_vp_own_fixes rc 1', out)
        self.assertIn('INSTSUITES FAIL', out)
        self.assertIn('SUITE test_vp_own_fixes_highlight SKIPPED (no tools/installer/tests/'
                      'test_vp_own_fixes_highlight.py in this checkout)', out)
        self.assertIn('SUITE table_check SKIPPED (--skip-table)', out)
        res = json.loads((self.out / 'suites.json').read_text(encoding='utf-8'))
        st = {s['name']: s['status'] for s in res['suites']}
        self.assertEqual(st['test_vp_own_fixes'], 'failed')
        self.assertEqual(st['test_vpui'], 'passed')
        self.assertIn('FAILED (failures=1)', (self.out / 'test_vp_own_fixes.log').read_text(encoding='utf-8'))

    def test_all_pass_with_table(self):
        for t in lt.OWN_FIX_TESTS + lt.OTHER_TESTS:
            self.put(t, PASS)
        (self.cut / 'tools' / 'installer' / 'vp_lua_fixes.py').write_text(TABLE, encoding='utf-8')
        rc, out = self.suites()
        self.assertEqual(rc, 0, out)
        self.assertIn('SUITE table_check rc 0', out)
        self.assertIn('INSTSUITES PASS', out)
        self.assertNotIn('SKIPPED', out)

    def test_table_failure_counts(self):
        self.put('test_vpui', PASS)
        (self.cut / 'tools' / 'installer' / 'vp_lua_fixes.py').write_text('import sys; sys.exit(1)\n',
                                                                          encoding='utf-8')
        rc, out = self.suites()
        self.assertEqual(rc, 1, out)
        self.assertIn('SUITE table_check rc 1', out)

    def test_own_fix_tests_run_without_isolation_others_with(self):
        probe = 'import sys; print("isolated", sys.flags.isolated); sys.exit(0)\n'
        self.put('test_vp_own_fixes', probe)
        self.put('test_vpfix', probe)
        rc, out = self.suites('--skip-table')
        self.assertEqual(rc, 0, out)
        self.assertIn('isolated 0', (self.out / 'test_vp_own_fixes.log').read_text(encoding='utf-8'))
        self.assertIn('isolated 1', (self.out / 'test_vpfix.log').read_text(encoding='utf-8'))

    def test_no_clone_is_a_usage_error(self):
        rc, out = run('suites', '--cut', str(self.cut), '--vp-clone', str(self.tmp / 'none'), '--no-quietlock')
        self.assertEqual(rc, 2, out)
        self.assertIn('--vp-clone', out)
        self.assertFalse((self.tmp / 'instsuites-cut').exists())


STEP2 = HERE.parent / 'evidence' / '5381' / 'vp548' / 'step2'


@unittest.skipUnless(STEP2.is_dir(), "an export: the 5.4.8 line's model scripts (tools/release/evidence/5381): not exported")
class TestModelScripts(unittest.TestCase):
    """The 5.4.8 line's model scripts call the tool in the right place (a static check: they need a real cut)."""

    def lines(self, name):
        return (STEP2 / name).read_text(encoding='utf-8').splitlines()

    def test_cut_script_carries_before_the_local_settings_copy(self):
        ls = self.lines('mkcut.sh')
        carry = [i for i, ln in enumerate(ls) if 'lineage_tests.py carry' in ln and '--commit' in ln]
        cp = [i for i, ln in enumerate(ls) if ln.startswith('cp -p deps/local-settings.ini')]
        self.assertEqual(len(carry), 1)
        self.assertEqual(len(cp), 1)
        self.assertLess(carry[0], cp[0])

    def test_tier_script_runs_the_suites_before_the_take_and_stops_on_failure(self):
        ls = self.lines('hot.sh')
        suites = [i for i, ln in enumerate(ls) if 'lineage_tests.py" suites' in ln]
        take = [i for i, ln in enumerate(ls) if 'take_tier.py' in ln and ln.startswith('python')]
        self.assertEqual(len(suites), 1)
        self.assertEqual(len(take), 1)
        self.assertLess(suites[0], take[0])
        block = '\n'.join(ls[suites[0]:take[0]])
        self.assertIn('exit 1', block)
        self.assertIn('C5_VP_CLONE:?', block)

    def test_main_repo_path_from_the_tier_script(self):
        ls = self.lines('hot.sh')
        line = next(ln for ln in ls if ln.startswith('MAINREPO='))
        ups = line.count('/..')
        self.assertEqual((STEP2.joinpath(*['..'] * ups)).resolve(), TOOL.parents[2])


if __name__ == '__main__':
    unittest.main()
