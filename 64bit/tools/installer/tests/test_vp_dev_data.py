"""Ticket 5493 (fork #81): the installer recognises development Vox Populi data that carries a release's 32-bit DLL.
Upstream commits the 32-bit DLL only at a release, so its master between releases has the last release's DLL with newer
data; a save made on the release's data then does not load on it (research/03-dll-engine-boundary/save-mod-mismatch.md
9). The version table's `modinfo` column (tools/installer/vp_releases.py) names the release's `(1)`/`(2)` .modinfo
files; the installer hashes the installed ones. A warning, never a refusal: one WARNING line in a silent run's log, a page
of its own (Next goes on, Cancel stops), the same paragraph on the finished page; nothing of Vox Populi is changed.

    python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests" -- ^
        python -I -X utf8 tools/installer/tests/test_vp_dev_data.py [-v] [-k PATTERN]

    C5_KEEP_SCRATCH=1  keep the scratch folder (its path is printed)

Fixture installers from tools/harness/tests/test_installer.py's synthetic work folders, with install_stub.iss (the
checks only; it writes a stub record): "Vox Populi 5.5.1" (a fixture DLL that a fixture version table names
Release-5.5.1, with fixture .modinfo hashes), and the same build from a 5-column table (no .modinfo hashes: not
checked). Ticket 5682 (fork #99): the 6-column table is vp_releases.py's own output on a synthetic git repository
with a Release-5.5.1 tag (the fixture DLL and .modinfo files, LF), so the installed files with Windows line endings
(CR LF) are checked against what the generator writes. Every install is silent, in test mode, on a hidden desktop; every tree is synthetic, under
C:/c5-64bit-work/2600/w2602/ (removed at the end). Nothing of the game or of Vox Populi is read.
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
import vp_releases  # noqa: E402

CP, DLL, q = ti.CP, ti.DLL, ti.q
VP = '(2) Vox Populi'
REL = 'Release-5.5.1'
VER = '5.5.1'
VP551 = ti.pe(0x14C, b'fixture: the Vox Populi 5.5.1 DLL of the 5493 tests')
CP_MI_NAME, VP_MI_NAME = '(1) Community Patch (v 152).modinfo', '(2) Vox Populi (v 17).modinfo'
REL_CP = b'<?xml version="1.0"?>\n<Mod id="cp">fixture: 5.5.1 Community Patch</Mod>\n'
REL_VP = b'<?xml version="1.0"?>\n<Mod id="vp">fixture: 5.5.1 Vox Populi</Mod>\n'
DEV_VP = b'<?xml version="1.0"?>\n<Mod id="vp">fixture: Vox Populi with one data file more</Mod>\n'
WARN = "WARNING: Vox Populi's data files "
DEV = 'development data, not a release'
OK_LINE = "Vox Populi's data files: those of the Vox Populi %s release" % VER
NOT_CHECKED = "Vox Populi's data files: not checked"
VPUI_WARN = "Vox Populi's interface files in "


def sha(b):
    return hashlib.sha256(b).hexdigest()


def crlf(b):
    """Ticket 5682: the bytes with Windows line endings (every LF gets a CR before it)."""
    return b.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


def git(repo, *args):
    r = subprocess.run(['git', '-C', str(repo), *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError('git %s: %s' % (' '.join(args), r.stderr))


def version_table(path: Path, modinfo=True):
    """modinfo: vp_releases.py's table of a synthetic repository whose Release-5.5.1 tag holds the fixture DLL and
    .modinfo files (ticket 5682); otherwise a 5-column fixture table (no .modinfo hashes)."""
    if modinfo:
        repo = path.parent / (path.stem + '-repo')
        for rel, b in ((CP + '/' + DLL, VP551), (CP + '/' + CP_MI_NAME, REL_CP), (VP + '/' + VP_MI_NAME, REL_VP)):
            (repo / rel).parent.mkdir(parents=True, exist_ok=True)
            (repo / rel).write_bytes(b)
        git(repo, 'init', '-q')
        git(repo, 'config', 'user.email', 'fixture@example.invalid')
        git(repo, 'config', 'user.name', 'fixture')
        git(repo, 'config', 'core.autocrlf', 'false')
        git(repo, 'add', '-A')
        git(repo, 'commit', '-q', '-m', REL)
        git(repo, 'tag', REL)
        path.write_text(vp_releases.table(repo), encoding='utf-8', newline='\n')
        return path
    head = '# sha256\tsize\trelease\tmajor_civs\tlink'
    row = '%s\t%d\t%s\t22\t%s%s' % (sha(VP551), len(VP551), REL, ti.LINK, REL)
    path.write_text('# fixture version table (ticket 5493 tests)\n' + head + '\n' + row + '\n', encoding='utf-8')
    return path


@unittest.skipUnless(ti.ISCC.is_file(), 'Inno Setup 6.2.2 is not installed')
class DevDataInstallerTests(unittest.TestCase):
    case = ti.InstallerTests.case
    run_setup = ti.InstallerTests.run_setup

    @classmethod
    def setUpClass(cls):
        ti.SCRATCH_ROOT.mkdir(parents=True, exist_ok=True)
        cls.tmp = Path(tempfile.mkdtemp(prefix='t5493-', dir=ti.SCRATCH_ROOT))
        cls.env = dict(os.environ, C5_QUIETLOCK_DIR=str(cls.tmp / 'locks'), C5_JOB_OWNER='test-5493')
        cls.desk = ti.HiddenDesktop('C5T5493')
        cls.n = 0
        empty = cls.tmp / 'vpui-empty.tsv'   # no VPUI reference: the VPUI check stays out of these cases
        empty.write_text('# no rows\n', encoding='utf-8')
        cls.exes, cls.records, cls.outs = {}, {}, {}
        for key, vt in (('six', version_table(cls.tmp / 'vt6.tsv')),
                        ('five', version_table(cls.tmp / 'vt5.tsv', modinfo=False))):
            w = ti.make_work(cls.tmp / ('w-' + key), 22, VP551, release=REL)
            out = cls.tmp / ('out-' + key)
            rc, txt = ti.build(w, out, '--vpui-table', str(empty), vt=vt, env=cls.env)
            if rc != 0:
                raise AssertionError('the %s fixture build failed (exit %d): %s' % (key, rc, txt))
            cls.records[key] = json.loads((out / 'build-record.json').read_text(encoding='utf-8'))
            cls.exes[key] = out / cls.records[key]['exe']['file']
            cls.outs[key] = out

    @classmethod
    def tearDownClass(cls):
        cls.desk.close()
        if os.environ.get('C5_KEEP_SCRATCH') == '1':
            print('scratch kept: %s' % cls.tmp, file=sys.stderr)
        else:
            shutil.rmtree(cls.tmp, ignore_errors=True)

    # --- helpers

    def trees(self, form, cp_mi=REL_CP, vp_mi=REL_VP):
        """A game and My Games with Vox Populi 5.5.1's fixture DLL in the given form and the given .modinfo files
        (None: no such file; for vp_mi also no (2) folder, as a Community Patch only install)."""
        t = self.case(**{form: VP551})
        cp = t.cp_mods if form == 'mods' else t.cp_pack
        if cp_mi is not None:
            (cp / CP_MI_NAME).write_bytes(cp_mi)
        if vp_mi is not None:
            (cp.parent / VP).mkdir()
            (cp.parent / VP / VP_MI_NAME).write_bytes(vp_mi)
        t.cp = cp
        return t

    def install(self, t, key='six'):
        before = {p: p.read_bytes() for p in t.cp.parent.rglob('*.modinfo')}
        page, vpui, fin = t.root / 'vpdata-page.txt', t.root / 'vpui-page.txt', t.root / 'finished.txt'
        rc, log = self.run_setup(t, 'install', '/P64VPDATAPAGETEST=' + q(str(page)), '/P64VPUIPAGETEST=' + q(str(vpui)),
                                 '/P64FINISHTEST=' + q(str(fin)), exe=self.exes[key])
        self.assertEqual(rc, 0, log[-3000:])
        self.assertIsNotNone(t.record(), 'the install did not go on: a warning must never block')
        self.assertEqual({p: p.read_bytes() for p in t.cp.parent.rglob('*.modinfo')}, before,
                         'the installer changed a .modinfo file')
        # the VPUI page stays out of it (no VPUI reference in these builds)
        self.assertEqual(vpui.read_text(encoding='utf-8').splitlines(), ['skip|1'])
        page_lines = page.read_text(encoding='utf-8', errors='replace').splitlines() if page.is_file() else []
        fin_text = ''.join(r[5:] for r in fin.read_text(encoding='utf-8', errors='replace').splitlines()
                           if r.startswith('text|')) if fin.is_file() else ''
        self.assertIn('Task Manager lists VP64Server.exe', fin_text, 'no finished page written')
        return log, page_lines, fin_text

    def warned(self, t, bad_file):
        log, page, fin = self.install(t)
        lines = [ln for ln in log.splitlines() if WARN in ln]
        self.assertEqual(len(lines), 1, log[-3000:])
        ln = lines[0]
        self.assertIn('checks: ' + WARN, ln)
        self.assertIn(DEV, ln)
        self.assertIn('the Vox Populi %s release' % VER, ln)
        self.assertIn(str(bad_file), ln)
        self.assertIn(ti.LINK + REL, ln)   # where the release is
        self.assertIn('(Silent install: installed anyway.)', ln)
        self.assertNotIn(VPUI_WARN, log)
        public = ln.split('checks: ', 1)[1].replace(str(self.tmp), '<scratch>')
        for internal in ('ticket', '5493', '5490', '#81', 'fork', 'modinfo column', 'MC'):
            self.assertNotIn(internal, public)
        # its own page: shown, with the text and the choice
        self.assertEqual(page[:1], ['skip|0'], page)
        body = '\n'.join(page[1:])
        self.assertIn(DEV, body)
        self.assertIn('text|Click Next to install the patch anyway, or Cancel to stop here: nothing has been changed yet.',
                      body)
        self.assertIn(WARN, fin)
        self.assertIn(DEV, fin)
        return ln

    def not_warned(self, t, key='six', want=OK_LINE):
        log, page, fin = self.install(t, key)
        self.assertNotIn(WARN, log)
        self.assertEqual(page, ['skip|1'])
        self.assertNotIn(DEV, fin)
        self.assertIn('checks: ' + want, log)
        return log

    # --- the build

    def test_build_carries_the_modinfo_hashes(self):
        inc = (self.outs['six'] / 'payload.iss').read_text(encoding='utf-8')
        # ticket 5682: each release file as committed (LF) and with CR LF line endings
        want = sorted({sha(REL_CP), sha(REL_VP), sha(crlf(REL_CP)), sha(crlf(REL_VP))})
        self.assertIn("VerRows.Add('%s|%s|22|%s%s|%s');" % (sha(VP551), REL, ti.LINK, REL, ','.join(want)), inc)
        inc5 = (self.outs['five'] / 'payload.iss').read_text(encoding='utf-8')
        self.assertIn("VerRows.Add('%s|%s|22|%s%s|-');" % (sha(VP551), REL, ti.LINK, REL), inc5)

    def test_build_writes_the_reference_into_vpproxy_ini(self):
        """Ticket 5494: the run-time check (the error report's [mods] line, the save-mods popup) reads the release and
        its .modinfo hashes from vpproxy.ini: two lines after pack=1, CRLF; the four lines before them as they were. A
        5-column table (no hashes): no such lines (the report says "not checked")."""
        want = sorted({sha(REL_CP), sha(REL_VP), sha(crlf(REL_CP)), sha(crlf(REL_VP))})
        ini = (self.outs['six'] / 'payload' / 'std' / 'vpproxy.ini').read_bytes()
        rows = ini.split(b'\r\n')
        self.assertEqual(rows[3:9], [b'mode=on', b'fallback_dll=CvGameCore_Expansion2_x86.dll', b'x64_dir=VP64', b'pack=1',
                                     b'vp_release=' + REL.encode(), b'vp_modinfo=' + ','.join(want).encode()], ini)
        self.assertNotIn(b'\n', ini.replace(b'\r\n', b''), 'a bare LF in vpproxy.ini')
        ini5 = (self.outs['five'] / 'payload' / 'std' / 'vpproxy.ini').read_bytes()
        self.assertNotIn(b'vp_release=', ini5)
        self.assertNotIn(b'vp_modinfo=', ini5)
        self.assertEqual(ini5.split(b'\r\n')[3:7],
                         [b'mode=on', b'fallback_dll=CvGameCore_Expansion2_x86.dll', b'x64_dir=VP64', b'pack=1'])
        # the payload's file list hashes the file as staged (the installer checks it)
        inc = (self.outs['six'] / 'payload.iss').read_text(encoding='utf-8')
        self.assertIn(sha(ini), inc.lower())

    # --- release data: as today, one line more

    def test_release_data_pass_mods_form(self):
        self.not_warned(self.trees('mods'))

    def test_release_data_pass_modpack_form(self):
        self.not_warned(self.trees('modpack'))

    def test_community_patch_only_checks_its_one_file(self):
        self.not_warned(self.trees('mods', vp_mi=None))

    # --- ticket 5682 (fork #99): the release's own files with Windows line endings (CR LF) are the release's

    def test_release_data_with_crlf_pass_mods_form(self):
        self.not_warned(self.trees('mods', cp_mi=crlf(REL_CP), vp_mi=crlf(REL_VP)))

    def test_release_data_with_crlf_pass_modpack_form(self):
        self.not_warned(self.trees('modpack', cp_mi=crlf(REL_CP), vp_mi=crlf(REL_VP)))

    def test_development_data_with_crlf_still_warn(self):
        t = self.trees('mods', cp_mi=crlf(REL_CP), vp_mi=crlf(DEV_VP))
        self.warned(t, t.cp.parent / VP / VP_MI_NAME)

    # --- development data: named, never blocked

    def test_development_data_warn_mods_form(self):
        t = self.trees('mods', vp_mi=DEV_VP)
        self.warned(t, t.cp.parent / VP / VP_MI_NAME)

    def test_development_data_warn_modpack_form(self):
        t = self.trees('modpack', vp_mi=DEV_VP)
        self.warned(t, t.cp.parent / VP / VP_MI_NAME)

    def test_a_changed_community_patch_modinfo_warns_too(self):
        t = self.trees('mods', cp_mi=b'<Mod>changed by hand</Mod>\n')
        self.warned(t, t.cp / CP_MI_NAME)

    # --- no reference, nothing to read: not checked, said once, no warning

    def test_table_without_the_column_does_not_check(self):
        self.not_warned(self.trees('mods', vp_mi=DEV_VP), key='five', want=NOT_CHECKED)

    def test_no_modinfo_files_is_not_checked(self):
        self.not_warned(self.trees('mods', cp_mi=None, vp_mi=None), want=NOT_CHECKED)


if __name__ == '__main__':
    unittest.main()
