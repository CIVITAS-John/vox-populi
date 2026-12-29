"""Hermetic tests of ticket 5625: build_installer.py has no default Community-Patch-DLL clone. A build that places Vox
Populi's own Lua fixes takes the clone from --vp-clone (or the setting C5_VP_CLONE) and is refused with one line
naming the argument without one, also when a complete clone sits where the old default pointed (the clone folder in
the home folder's Documents/GitHub; the home folder is a temporary folder for the test).

    python -I -X utf8 tools/installer/tests/test_vp_clone_explicit.py -v

Offline and quick: --stage-only (no ISCC), a synthetic take (tools/harness/tests/test_installer.py's make_work with a
stand-in server.exe that is never run: the refusal comes before anything is staged), a synthetic upstream clone and
fix table (test_vpfix_build.py's make_clone and the real generator rules). The scratch folder is the system temporary
folder (set TEMP to keep it elsewhere). Nothing of Vox Populi or of the game is used (D83).
"""
from __future__ import annotations

import io
import os
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
REPO = INST.parent.parent
sys.path.insert(0, str(REPO / 'tools' / 'harness' / 'tests'))
sys.path.insert(0, str(INST))
sys.path.insert(0, str(HERE))
import test_installer as ti  # noqa: E402
import vp_lua_fixes  # noqa: E402
import test_vpfix_build as tvb  # noqa: E402

NEVER_RUN_SERVER = ti.pe(0x8664, b'stand-in server.exe of ticket 5625: never run')


class ExplicitClone(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5625-'))
        cls.home = cls.tmp / 'home'
        cls.home_clone = cls.home / 'Documents' / 'GitHub' / 'Community-Patch-DLL'
        repo, _, _, commits = tvb.make_clone(cls.tmp, ti.RELEASE, ti.VP_STD)
        cls.home_clone.parent.mkdir(parents=True)
        shutil.move(str(repo), str(cls.home_clone))          # a complete clone where the old default pointed
        cls.clone = cls.tmp / 'take-clone'
        tvb.git(cls.tmp, 'clone', '-q', str(cls.home_clone), str(cls.clone))   # the take's own, named explicitly
        saved = vp_lua_fixes.FIXES
        vp_lua_fixes.FIXES = [(c, 90000 + i, 'test fix') for i, c in enumerate(commits)]
        try:
            cls.table = cls.tmp / 'vp_lua_fixes.tsv'
            rc = vp_lua_fixes.main(['--fork', str(cls.clone), '--release', ti.RELEASE, '--out', str(cls.table)])
            assert rc == 0, rc
        finally:
            vp_lua_fixes.FIXES = saved
        cls.vt = ti.version_table(cls.tmp / 'vp_releases.tsv')
        cls.w = ti.make_work(cls.tmp / 'w22', 22, ti.VP_STD, server_bytes=NEVER_RUN_SERVER)
        cls.env = {k: v for k, v in os.environ.items() if k != 'C5_VP_CLONE'}
        cls.env.update(USERPROFILE=str(cls.home), HOME=str(cls.home), C5_QUIETLOCK_DIR=str(cls.tmp / 'locks'),
                       C5_JOB_OWNER='test-5625')
        cls.n = 0

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def out(self):
        type(self).n += 1
        return self.tmp / f'out{self.n}'

    def build(self, *extra, env=None):
        o = self.out()
        rc, txt = ti.build(self.w, o, '--vp-fix-table', str(self.table), '--stage-only', *extra, vt=self.vt,
                           env=env or self.env, inc='install.iss')
        return rc, txt, o

    def test_no_clone_named_is_refused_with_a_clone_in_the_home_github_folder(self):
        self.assertTrue((self.home_clone / '.git').is_dir())
        rc, txt, o = self.build()
        self.assertEqual(rc, 4, txt)
        refused = [ln for ln in txt.splitlines() if ln.startswith('build_installer: REFUSED:')]
        self.assertEqual(len(refused), 1, txt)
        self.assertIn('--vp-clone is needed', refused[0])
        self.assertIn('no default (ticket 5625)', refused[0])
        self.assertFalse((o / 'payload').exists(), 'nothing is staged before the refusal')
        self.assertNotIn(str(self.home_clone), txt)

    def test_named_clone_passes_the_refusal(self):
        # the stand-in server.exe is not run: the build stops at the options page, after the fixes are staged from
        # the named clone (in process, options_page replaced by a stop)
        import build_installer as bi

        class Stop(bi.Failed):
            pass

        def stop(*a, **kw):
            raise Stop('STOP-AFTER-VPFIX')

        saved = (bi.options_page, {k: os.environ.get(k) for k in ('USERPROFILE', 'HOME', 'C5_VP_CLONE')})
        for how in ('argument', 'setting'):
            o = self.out()
            argv = ['--work', str(self.w), '--out', str(o), '--install-inc', 'install.iss', '--test-build',
                    '--version-table', str(self.vt), '--vp-fix-table', str(self.table), '--stage-only']
            try:
                bi.options_page = stop
                os.environ.update(USERPROFILE=str(self.home), HOME=str(self.home))
                if how == 'argument':
                    os.environ.pop('C5_VP_CLONE', None)
                    argv += ['--vp-clone', str(self.clone)]
                else:
                    os.environ['C5_VP_CLONE'] = str(self.clone)
                buf = io.StringIO()
                with redirect_stdout(buf):
                    rc = bi.main(argv)
            finally:
                bi.options_page = saved[0]
                for k, v in saved[1].items():
                    if v is None:
                        os.environ.pop(k, None)
                    else:
                        os.environ[k] = v
            self.assertEqual(rc, 1, buf.getvalue())
            self.assertIn('STOP-AFTER-VPFIX', buf.getvalue())
            self.assertTrue((o / 'payload' / 'vpfix' / 'vpfix.tsv').is_file(), how)

    def test_build_without_fixes_needs_no_clone(self):
        # a build whose VP release has no fix rows reads no clone: no refusal for want of one
        w = ti.make_work(self.tmp / 'w-other', 22, ti.VP_OTHER, server_bytes=NEVER_RUN_SERVER)
        o = self.out()
        rc, txt = ti.build(w, o, '--vp-fix-table', str(self.table), '--stage-only', vt=self.vt, env=self.env,
                           inc='install.iss')
        self.assertNotIn('--vp-clone is needed', txt)

    def test_help_names_no_default(self):
        import build_installer as bi
        self.assertFalse(hasattr(bi, 'VP_CLONE'), 'no module-level default clone (ticket 5625)')
        src = (INST / 'build_installer.py').read_text(encoding='utf-8')
        self.assertNotIn("default=str(VP_CLONE)", src)


if __name__ == '__main__':
    unittest.main()
