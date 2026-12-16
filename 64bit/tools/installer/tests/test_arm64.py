"""Ticket 5084 (fork #24): the installer on Windows 11 on ARM. It starts there (ArchitecturesAllowed=x64 arm64) and
says, on one page right after the welcome, that the patch was never tested on Windows on ARM; Next goes on, Cancel
stops. A silent run logs the same sentence in one WARNING line and goes on. Every x64 run is as before: no page, no line.

    python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests" -- ^
        python -I -X utf8 tools/installer/tests/test_arm64.py [-v] [-k PATTERN]

No ARM machine exists here: the native ARM64 check (Inno's IsARM64) is faked in test mode by /P64ARCH=arm64, which
the script reads only under /P64TEST=1. The page's text comes from /P64ARMPAGETEST=<file> (written at InitializeWizard,
without a window). It reuses tools/harness/tests/test_installer.py's fixtures (synthetic take_release work folders, a
fixture Vox Populi DLL, the hidden desktop, silent test-mode runs); the installer is built with install_stub.iss.
Nothing of the game, of Vox Populi or of the owner's Documents is read or written; every tree is under
C:/c5-64bit-work/2600/w2602/ (removed at the end). The static checks need no Inno Setup.
research/06-tooling-and-workflows/windows-arm64.md.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
REPO = INST.parent.parent
sys.path.insert(0, str(REPO / 'tools' / 'harness' / 'tests'))
import test_installer as ti  # noqa: E402

ISS = INST / 'patch64.iss'
WARN = 'WARNING: untested platform: Windows on ARM (ARM64). '
NOTICE = ('The 64-bit patch was never tested on Windows on ARM: Civilization V and Vox Populi are known to run there, '
          "but whether the patch's 64-bit program (run by Windows' x64 emulation) and the picture it shares with the "
          'game work on this computer is not known.')


def ispp_expand(script: str, value: str) -> str:
    """Expand {#Name} in a [Setup] value the way ISPP does, for the script's string defines of the form
    `#define Name "text"` or `#define Name Other + "text"` (ticket 5382 moved the links into such defines; 5489)."""
    defines = {}
    for name, expr in re.findall(r'^#define\s+(\w+)\s+(.+?)\s*$', script, re.M):
        parts = [p.strip() for p in expr.split('+')]
        out = []
        for p in parts:
            if len(p) >= 2 and p[0] == p[-1] == '"':
                out.append(p[1:-1])
            elif p in defines:
                out.append(defines[p])
            else:
                out = None   # not a plain string define (a number, a call): left alone
                break
        if out is not None:
            defines[name] = ''.join(out)
    return re.sub(r'\{#(\w+)\}', lambda m: defines.get(m.group(1), m.group(0)), value)


# the page names the script's own AppSupportURL (through ISPP's SetupSetting), whatever it is, as ISPP expands it
_SCRIPT = ISS.read_text(encoding='utf-8')
SUPPORT = ispp_expand(_SCRIPT, re.search(r'^AppSupportURL=(\S+)', _SCRIPT, re.M).group(1))


class StaticTests(unittest.TestCase):
    """The script's text (no installer is built)."""

    @classmethod
    def setUpClass(cls):
        cls.text = ISS.read_text(encoding='utf-8')

    def setup_lines(self, key):
        return [ln.split('=', 1)[1].strip() for ln in self.text.splitlines()
                if ln.split('=', 1)[0].strip().lower() == key.lower() and not ln.lstrip().startswith(';')]

    def test_support_url_expanded(self):
        # the page shows the URL as ISPP expands it, so the expectation must be expanded too (ticket 5489)
        self.assertNotIn('{#', SUPPORT)
        self.assertRegex(SUPPORT, r'^https://\S+$')

    def test_x64_and_arm64_allowed(self):
        self.assertEqual(self.setup_lines('ArchitecturesAllowed'), ['x64 arm64'])

    def test_no_names_inno_622_does_not_know(self):
        # x64compatible / x64os / win64 came with Inno Setup 6.3; the pinned 6.2.2 (build_installer.ISCC_SHA256) would
        # stop the compile on them
        for ln in self.setup_lines('ArchitecturesAllowed'):
            for word in ln.split():
                self.assertIn(word, ('x86', 'x64', 'arm64', 'ia64'))

    def test_install_mode_unchanged(self):
        # still 32-bit install mode: the registry reads name HKLM64 themselves, nothing else moves
        self.assertEqual(self.setup_lines('ArchitecturesInstallIn64BitMode'), [])

    def test_fake_only_in_test_mode(self):
        m = re.search(r"ArmOn := (.+);", self.text)
        self.assertIsNotNone(m)
        self.assertEqual(m.group(1), "IsARM64 or (TestMode and (Lowercase(ExpandConstant('{param:P64ARCH|}')) = 'arm64'))")
        self.assertEqual(self.text.count('{param:P64ARCH|}'), 1, '/P64ARCH is read once, under TestMode')
        self.assertIn('if TestMode and (ExpandConstant(\'{param:P64ARMPAGETEST|}\') <> \'\') then', self.text)

    def test_page_skipped_unless_arm(self):
        self.assertRegex(self.text, r"if PageID = ArmPage\.ID then\s+Result := not ArmOn;")
        self.assertIn('ArmPage := CreateOutputMsgPage(wpWelcome,', self.text)


@unittest.skipUnless(ti.ISCC.is_file(), 'Inno Setup 6.2.2 is not installed')
class SilentRunTests(unittest.TestCase):
    """Silent test-mode runs of a stub installer (install_stub.iss), with and without /P64ARCH=arm64."""

    case = ti.InstallerTests.case
    run_setup = ti.InstallerTests.run_setup

    @classmethod
    def setUpClass(cls):
        ti.SCRATCH_ROOT.mkdir(parents=True, exist_ok=True)
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5084-', dir=ti.SCRATCH_ROOT))
        cls.env = dict(os.environ, C5_QUIETLOCK_DIR=str(cls.tmp / 'locks'), C5_JOB_OWNER='test-5084')
        cls.desk = ti.HiddenDesktop('C5T5084')
        cls.vt = ti.version_table(cls.tmp / 'vp_releases.tsv')
        w = ti.make_work(cls.tmp / 'w22', 22, ti.VP_STD)
        out = cls.tmp / 'out'
        rc, txt = ti.build(w, out, vt=cls.vt, env=cls.env)
        if rc != 0:
            raise AssertionError('the fixture build failed (exit %d): %s' % (rc, txt))
        rec = json.loads((out / 'build-record.json').read_text(encoding='utf-8'))
        cls.exe = out / rec['exe']['file']
        cls.n = 0

    @classmethod
    def tearDownClass(cls):
        cls.desk.close()
        if os.environ.get('C5_KEEP_SCRATCH') == '1':
            print('scratch kept: %s' % cls.tmp, file=sys.stderr)
        else:
            shutil.rmtree(cls.tmp, ignore_errors=True)

    def page(self, t, *extra):
        f = t.root / 'armpage.txt'
        rc, log = self.run_setup(t, 'install', '/P64ARMPAGETEST=' + ti.q(str(f)), *extra)
        self.assertTrue(f.is_file(), log[-3000:])
        return rc, log, f.read_text(encoding='utf-8', errors='replace').splitlines()

    def test_arm64_silent_goes_on_with_one_warning_line(self):
        t = self.case(mods=ti.VP_STD)
        rc, log = self.run_setup(t, 'install', '/P64ARCH=arm64')
        self.assertEqual(rc, 0, log[-3000:])
        self.assertIsNotNone(t.record(), 'the silent ARM64 run did not install')
        self.assertIn(WARN + NOTICE + ' (Silent install: going on.)', log)
        self.assertEqual(log.count('untested platform'), 1)

    def test_x64_silent_has_no_line(self):
        t = self.case(mods=ti.VP_STD)
        rc, log = self.run_setup(t, 'install')
        self.assertEqual(rc, 0, log[-3000:])
        self.assertIsNotNone(t.record())
        self.assertNotIn('untested platform', log)
        self.assertNotIn('Windows on ARM', log)

    def test_other_p64arch_values_change_nothing(self):
        t = self.case(mods=ti.VP_STD)
        rc, log = self.run_setup(t, 'install', '/P64ARCH=x64')
        self.assertEqual(rc, 0, log[-3000:])
        self.assertNotIn('untested platform', log)

    def test_arm64_page_text(self):
        t = self.case(mods=ti.VP_STD)
        rc, log, rows = self.page(t, '/P64ARCH=arm64')
        self.assertEqual(rc, 0, log[-3000:])
        self.assertEqual(rows[0], 'skip|0')
        text = '\n'.join(r[len('text|'):] for r in rows[1:] if r.startswith('text|'))
        self.assertIn(NOTICE, text)
        self.assertIn(SUPPORT, text)
        self.assertIn('vp64helper.exe', text)
        self.assertIn('choose Remove', text)
        self.assertIn('Click Next to go on anyway, or Cancel to stop here: nothing has been changed yet.', text)

    def test_x64_page_skipped(self):
        t = self.case(mods=ti.VP_STD)
        rc, log, rows = self.page(t)
        self.assertEqual(rc, 0, log[-3000:])
        self.assertEqual(rows, ['skip|1'])

    def test_arm64_refusal_unchanged(self):
        # the notice adds a line and refuses nothing; a check that refuses still refuses (exit 7)
        t = self.case()
        rc, log = self.run_setup(t, 'install', '/P64ARCH=arm64')
        self.assertEqual(rc, 7, log[-3000:])
        self.assertIn(WARN, log)
        self.assertIsNone(t.record())


if __name__ == '__main__':
    unittest.main()
