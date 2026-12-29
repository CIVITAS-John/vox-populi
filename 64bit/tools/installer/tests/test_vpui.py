"""Ticket 5096 (fork #26 / #27): the installer warns when Vox Populi's interface files, the game's
Assets\\DLC\\VPUI\\Core\\Highlights.xml, are older than the Vox Populi it installs over, or missing (VP 5.5's Worker Planner
needs VP 5.5's file; with VP 5.4.8's the game crashes, patch on or off: research/06-tooling-and-workflows/
fork26-worker-planner-crash.md). A warning, never a refusal: one page (Next goes on, Cancel stops), one WARNING line in
a silent run's log, the same paragraph on the finished page; the file is only read.

    python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests" -- ^
        python -I -X utf8 tools/installer/tests/test_vpui.py [-v] [-k PATTERN]

    C5_VP_CLONE        the Community-Patch-DLL clone (no default since ticket 5625); the cases with
                       Vox Populi's real Highlights.xml (read at test time with `git show Release-<v>:VPUI/Core/
                       Highlights.xml`, never copied into the repository) skip without a clone holding both tags
    C5_KEEP_SCRATCH=1  keep the scratch folder (its path is printed)

Three fixture installers from tools/harness/tests/test_installer.py's synthetic work folders, with install_stub.iss
(the checks only; it writes a stub record): one for "Vox Populi 5.5" and one for "Vox Populi 5.4.8" (a fixture DLL that
a fixture version table names Release-5.5 / Release-5.4.8), both with the committed tools/installer/vpui_styles.tsv, and
one 5.5 build with an empty table (no check). Every install is silent, in test mode, on a hidden desktop; every tree
is synthetic, under C:/c5-64bit-work/2600/w2602/ (removed at the end). Nothing of the game is read.
"""
from __future__ import annotations

import hashlib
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

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625: no default
OLD, NEW = '5.4.8', '5.5'
CP, DLL, q = ti.CP, ti.DLL, ti.q
VP55 = ti.pe(0x14C, b'fixture: the Vox Populi 5.5 DLL of the 5096 tests')
VP548 = ti.pe(0x14C, b'fixture: the Vox Populi 5.4.8 DLL of the 5096 tests')
WARN = "WARNING: Vox Populi's interface files in "
OK_LINE = "Vox Populi's interface files: "


def real(version):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', 'Release-%s:%s' % (version, vpui_check.CLONE_PATH)],
                       capture_output=True)
    return r.stdout if r.returncode == 0 and r.stdout else None


HAVE_CLONE = (CLONE / '.git').exists() and real(OLD) is not None and real(NEW) is not None
WHY_CLONE = 'needs a Community-Patch-DLL clone with Release-5.4.8 and Release-5.5 (C5_VP_CLONE)'


def synthetic(n, marker='WorkerPlanSelected', crlf=True, extra=b''):
    """A Highlights.xml of n styles (the last one named marker, when given), with a commented-out style and an
    upper-case tag with a tab, to hold the count rule of vpui_check.count_styles and patch64.iss VpuiStyleCount."""
    nl = b'\r\n' if crlf else b'\n'
    lines = [b'<?xml version="1.0" encoding="utf-8"?>', b'<Highlights>',
             b'\t<!-- <style name="Commented" type="HexContour" width=".2"/> -->']
    for i in range(n):
        name = marker if (marker and i == n - 1) else 'S%02d' % i
        tag = b'<STYLE\t' if i == 1 else b'<style '
        lines.append(b'\t' + tag + b'name="' + name.encode() + b'" type="HexContour" width=".2"/>')
    lines += [extra, b'</Highlights>', b'']
    return nl.join(lines)


def tree(root: Path) -> dict:
    return {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(root.rglob('*')) if p.is_file()} if root.exists() else {}


class CountRuleTests(unittest.TestCase):
    """vpui_check's count rule and the committed table, without Inno Setup."""

    def test_synthetic_counts(self):
        self.assertEqual(vpui_check.count_styles(synthetic(60)), 60)
        self.assertEqual(vpui_check.count_styles(synthetic(60, crlf=False)), 60)
        self.assertEqual(vpui_check.count_styles(b'<styles/><style/><style\n name="a"/>'), 1)
        self.assertTrue(vpui_check.has_marker(synthetic(3), 'WorkerPlanSelected'))
        self.assertFalse(vpui_check.has_marker(synthetic(3, marker=''), 'WorkerPlanSelected'))
        self.assertFalse(vpui_check.has_marker(b'<!-- <style name="WorkerPlanSelected"/> -->', 'WorkerPlanSelected'))

    def test_committed_table(self):
        rows = vpui_check.read_table()
        self.assertEqual(rows[OLD], {'styles': 43, 'marker': '', 'where': ''})
        self.assertEqual(rows[NEW]['styles'], 60)
        self.assertEqual(rows[NEW]['marker'], 'WorkerPlanSelected')

    @unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
    def test_table_matches_the_clone(self):
        r = subprocess.run([sys.executable, '-I', str(INST / 'vpui_check.py'), '--fork', str(CLONE), '--check'],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(vpui_check.count_styles(real(OLD)), 43)
        self.assertEqual(vpui_check.count_styles(real(NEW)), 60)
        self.assertFalse(vpui_check.has_marker(real(OLD), 'WorkerPlanSelected'))


def version_table(path: Path):
    rows = ['# fixture version table (ticket 5096 tests)', '# sha256\tsize\trelease\tmajor_civs\tlink']
    for b, rel in ((VP548, 'Release-5.4.8'), (VP55, 'Release-5.5')):
        rows.append('%s\t%d\t%s\t22\t%s%s' % (ti.sha(b), len(b), rel, ti.LINK, rel))
    path.write_text('\n'.join(rows) + '\n', encoding='utf-8')
    return path


@unittest.skipUnless(ti.ISCC.is_file(), 'Inno Setup 6.2.2 is not installed')
class VpuiInstallerTests(unittest.TestCase):
    case = ti.InstallerTests.case
    run_setup = ti.InstallerTests.run_setup

    @classmethod
    def setUpClass(cls):
        ti.SCRATCH_ROOT.mkdir(parents=True, exist_ok=True)
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5096-', dir=ti.SCRATCH_ROOT))
        cls.env = dict(os.environ, C5_QUIETLOCK_DIR=str(cls.tmp / 'locks'), C5_JOB_OWNER='test-5096')
        cls.desk = ti.HiddenDesktop('C5T5096')
        cls.n = 0
        vt = version_table(cls.tmp / 'vp_releases.tsv')
        empty = cls.tmp / 'vpui-empty.tsv'
        empty.write_text('# no rows\n', encoding='utf-8')
        cls.exes, cls.records = {}, {}
        for key, rel, dll, extra in (('55', 'Release-5.5', VP55, ()), ('548', 'Release-5.4.8', VP548, ()),
                                     ('55-none', 'Release-5.5', VP55, ('--vpui-table', str(empty)))):
            w = ti.make_work(cls.tmp / ('w-' + key), 22, dll, release=rel)
            out = cls.tmp / ('out-' + key)
            rc, txt = ti.build(w, out, *extra, vt=vt, env=cls.env)
            if rc != 0:
                raise AssertionError('the %s fixture build failed (exit %d): %s' % (key, rc, txt))
            cls.records[key] = json.loads((out / 'build-record.json').read_text(encoding='utf-8'))
            cls.records[key]['stdout'] = txt
            cls.exes[key] = out / cls.records[key]['exe']['file']

    @classmethod
    def tearDownClass(cls):
        cls.desk.close()
        if os.environ.get('C5_KEEP_SCRATCH') == '1':
            print('scratch kept: %s' % cls.tmp, file=sys.stderr)
        else:
            shutil.rmtree(cls.tmp, ignore_errors=True)

    # --- helpers

    def trees(self, form, dll, highlights, folder=True):
        """A game and My Games with Vox Populi in the given form, and VPUI as given: bytes, or None (no file; no folder
        either when folder is False)."""
        t = self.case(**{form: dll})
        vpui = t.game / 'Assets' / 'DLC' / 'VPUI'
        if folder:
            (vpui / 'Core').mkdir(parents=True)
            (vpui / 'VPUI_0.Civ5Pkg').write_bytes(b'fixture')
        if highlights is not None:
            (vpui / 'Core' / 'Highlights.xml').write_bytes(highlights)
        t.vpui = vpui
        return t

    def install(self, t, key='55'):
        before = tree(t.vpui)
        page, fin = t.root / 'vpui-page.txt', t.root / 'finished.txt'
        rc, log = self.run_setup(t, 'install', '/P64VPUIPAGETEST=' + q(str(page)), '/P64FINISHTEST=' + q(str(fin)),
                                 exe=self.exes[key])
        self.assertEqual(rc, 0, log[-3000:])
        self.assertIsNotNone(t.record(), 'the install did not go on')
        self.assertEqual(tree(t.vpui), before, 'the installer changed Assets\\DLC\\VPUI')
        page_lines = page.read_text(encoding='utf-8', errors='replace').splitlines() if page.is_file() else []
        # the finished page's box as it shows it, wrapped: joined back with nothing between the lines (as test_installer)
        fin_text = ''.join(r[5:] for r in fin.read_text(encoding='utf-8', errors='replace').splitlines()
                           if r.startswith('text|')) if fin.is_file() else ''
        self.assertIn('Task Manager lists VP64Server.exe', fin_text, 'no finished page written')   # 5135 (D366)
        return log, page_lines, fin_text

    def warned(self, t, why, key='55', ver=NEW):
        log, page, fin = self.install(t, key)
        lines = [ln for ln in log.splitlines() if WARN in ln]
        self.assertEqual(len(lines), 1, log[-3000:])
        # one line in a silent run's log: the hidden page passed on the way logs nothing of its own
        self.assertEqual(log.count("Vox Populi's interface files in "), 1, log[-3000:])
        ln = lines[0]
        self.assertIn('checks: ' + WARN + str(t.vpui) + ' ', ln)
        self.assertIn(why, ln)
        self.assertIn("run Vox Populi %s's own installer once" % ver, ln)
        self.assertIn('or copy the VPUI folder of Vox Populi %s into %s, replacing the old one.'
                      % (ver, t.game / 'Assets' / 'DLC'), ln)
        # ticket 5158 (MC #28561): the text names the one game-folder file the installer may change; ticket 5295 (MC
        # #34915): and the one file its Lua fixes may add to this very folder. Ticket 5384: that sentence only in a build
        # whose fixes add the file (P64VpFixAddsFile, test_vp55); these fixture DLLs have no fix rows, so it is not said
        # ticket 5476 (D411): and EUI's OptionsMenu.lua
        self.assertIn('This installer does not change that folder. The only files of the game folder it may change are '
                      "EUI's Assets\\DLC\\UI_bc1\\GameSetup\\PopulateUniques.lua and "
                      "Assets\\DLC\\UI_bc1\\Options\\OptionsMenu.lua, each only when it is Vox Populi's own, as "
                      'one of its Lua fixes. (Silent install: installed anyway.)', ln)
        self.assertNotIn('LoadMenu.lua', ln)
        self.assertIn('with or without this patch.', ln)
        public = ln.split('checks: ', 1)[1].replace(str(self.tmp), '<scratch>')   # the scratch folder's name has 5096
        for internal in ('ticket', '5096', '5092', '#26', '#27', 'fork'):
            self.assertNotIn(internal, public)
        self.assertEqual(page[0], 'skip|0', page)
        body = '\n'.join(page[1:])
        self.assertIn('text|' + WARN[len('WARNING: '):] + str(t.vpui), body)
        self.assertIn('text|To fix it, run Vox Populi %s' % ver, body)
        self.assertIn('text|Click Next to install the patch anyway, or Cancel to stop here: nothing has been changed yet.',
                      body)
        self.assertIn(WARN + str(t.vpui), fin)
        self.assertIn('This installer does not change that folder. The only files of the game folder it may change are '
                      "EUI's Assets\\DLC\\UI_bc1\\GameSetup\\PopulateUniques.lua", fin)   # ticket 5295, 5384, 5476
        return ln

    def not_warned(self, t, key='55', want=None):
        log, page, fin = self.install(t, key)
        self.assertNotIn(WARN, log)
        self.assertEqual(page, ['skip|1'])
        self.assertNotIn('WARNING: Vox Populi', fin)
        if want:
            self.assertIn('checks: ' + want, log)
        return log

    # --- VP 5.5: the cases of the ticket

    @unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
    def test_55_with_548_vpui_warns_mods_form(self):
        t = self.trees('mods', VP55, real(OLD))
        ln = self.warned(t, 'has 43 highlight styles, Vox Populi 5.5\'s has 60, and none named WorkerPlanSelected')
        self.assertIn('are older than your Vox Populi 5.5:', ln)
        self.assertIn('(for example when you open the Worker Planner)', ln)

    @unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
    def test_55_with_548_vpui_warns_modpack_form(self):
        t = self.trees('modpack', VP55, real(OLD))
        self.warned(t, 'has 43 highlight styles, Vox Populi 5.5\'s has 60, and none named WorkerPlanSelected')

    @unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
    def test_55_with_55_vpui_quiet_both_forms(self):
        for form in ('mods', 'modpack'):
            with self.subTest(form=form):
                t = self.trees(form, VP55, real(NEW))
                self.not_warned(t, want=OK_LINE + str(t.vpui / 'Core' / 'Highlights.xml') +
                                " has 60 highlight styles (Vox Populi 5.5's has 60).")

    def test_55_missing_file_warns_both_forms(self):
        for form in ('mods', 'modpack'):
            with self.subTest(form=form):
                t = self.trees(form, VP55, None)
                ln = self.warned(t, str(t.vpui / 'Core' / 'Highlights.xml') + ' is missing.')
                self.assertIn('are missing:', ln)

    def test_55_missing_folder_warns(self):
        t = self.trees('modpack', VP55, None, folder=False)
        self.warned(t, 'the folder %s is missing.' % t.vpui)

    def test_55_count_rule_matches_the_python_rule(self):
        # 60 styles with the marker, CRLF, a commented-out style and an upper-case tag: no warning
        t = self.trees('mods', VP55, synthetic(60))
        self.not_warned(t, want=OK_LINE + str(t.vpui / 'Core' / 'Highlights.xml') + ' has 60 highlight styles')
        # 59: one short (the commented-out style does not count)
        t = self.trees('mods', VP55, synthetic(59))
        self.assertEqual(vpui_check.count_styles(synthetic(59)), 59)
        self.warned(t, "has 59 highlight styles, Vox Populi 5.5's has 60.")
        # enough styles but not the marker
        t = self.trees('mods', VP55, synthetic(61, marker=''))
        self.warned(t, "has 61 highlight styles, Vox Populi 5.5's has 60, and none named WorkerPlanSelected.")

    # --- VP 5.4.8 and no reference

    @unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
    def test_548_with_548_or_55_vpui_quiet(self):
        for name, b in ((OLD, real(OLD)), (NEW, real(NEW))):
            with self.subTest(vpui=name):
                t = self.trees('mods', VP548, b)
                self.not_warned(t, key='548', want=OK_LINE + str(t.vpui / 'Core' / 'Highlights.xml') +
                                " has %d highlight styles (Vox Populi 5.4.8's has 43)." % (43 if name == OLD else 60))

    def test_548_missing_warns_without_a_place(self):
        t = self.trees('mods', VP548, None)
        ln = self.warned(t, 'is missing.', key='548', ver=OLD)
        self.assertNotIn('Worker Planner', ln)
        self.assertIn('the game crashes when it shows one, with or without this patch.', ln)

    def test_no_reference_no_check(self):
        t = self.trees('mods', VP55, None)
        self.not_warned(t, key='55-none', want="Vox Populi's interface files (Assets\\DLC\\VPUI): not checked (this "
                                               "installer has no reference for Vox Populi 5.5).")
        self.assertIn('LOUD: %s has no row for Vox Populi 5.5' % (self.tmp / 'vpui-empty.tsv'),
                      self.records['55-none']['stdout'])
        self.assertIsNone(self.records['55-none']['vpui_check'])
        self.assertEqual(self.records['55']['vpui_check']['styles'], 60)
        self.assertEqual(self.records['548']['vpui_check']['styles'], 43)

    def test_removal_does_not_check(self):
        t = self.trees('mods', VP55, None)
        log, _page, _fin = self.install(t)
        self.assertIn(WARN, log)
        rc, log = self.run_setup(t, 'remove', exe=self.exes['55'])
        self.assertEqual(rc, 0, log[-3000:])
        self.assertNotIn("Vox Populi's interface files", log)


if __name__ == '__main__':
    unittest.main()
