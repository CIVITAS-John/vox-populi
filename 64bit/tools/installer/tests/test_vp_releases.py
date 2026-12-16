"""Ticket 5493 (fork #81): the version table's `modinfo` column and the data check that tells a Vox Populi release's
data from development data carrying the same 32-bit DLL (research/03-dll-engine-boundary/save-mod-mismatch.md 9,
research/06-tooling-and-workflows/installer-notes.md 4.2).

    python -I -X utf8 tools/installer/tests/test_vp_releases.py [-v]

    C5_VP_CLONE        the Community-Patch-DLL clone; the cases on the real tags (Release-5.5, Release-5.5.1) skip
                       without one
    C5_KEEP_SCRATCH=1  keep the scratch folder (its path is printed)

The generator runs on a synthetic git repository made under C:/c5-64bit-work/5493/tests (removed at the end): three
Release-* tags, two of them with the same DLL and different .modinfo files. The real-tag cases read the clone with
`git show` (read only) and compare hashes; no file of Vox Populi goes into the repository.
"""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_releases  # noqa: E402

SCRATCH = Path('C:/c5-64bit-work/5493/tests')
CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path.home() / 'Documents' / 'GitHub' / 'Community-Patch-DLL'))
CP, VP = '(1) Community Patch', '(2) Vox Populi'
DLL = 'CvGameCore_Expansion2.dll'
# Release-5.5.1's (1) and (2) .modinfo (upstream 7b6fd9864, read 2026-12-11) and upstream master's (2) .modinfo after
# Better Lakes (#13736, 62d05b2d6), whose 32-bit DLL is still 5.5.1's (git blob 57948f56...): fork #81's data
SHA_551_CP = 'd5ece88d65ec785d9e62d2125645693d46365fe652533ed2804fa5b0fa289856'
SHA_551_VP = '9afc97a9830f8fc3156deca751b62ed4640384f24c7e96893cb503a27862e436'
SHA_MASTER_VP = 'f96f8b738402e2add530944ba97dcf09679284912bf4538637b03baffae34457'
SHA_551_DLL22 = '68737006f15cc86f8a5f322f6ca0bbee999162a87837379d2d60d59228645d62'
SHA_551_DLL43 = '892d0763de867d10809ff4682272c305103811880cfad9ba8c32a19b0ed528f9'


def sha(b):
    return hashlib.sha256(b).hexdigest()


def git(repo, *args):
    r = subprocess.run(['git', '-C', str(repo), *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError('git %s: %s' % (' '.join(args), r.stderr))
    return r.stdout


def clone_ok():
    if not (CLONE / '.git').exists():
        return False
    r = subprocess.run(['git', '-C', str(CLONE), 'tag', '-l', 'Release-5.5', 'Release-5.5.1'], capture_output=True,
                       text=True)
    return set(r.stdout.split()) == {'Release-5.5', 'Release-5.5.1'}


HAVE_CLONE = clone_ok()
WHY_CLONE = 'needs a Community-Patch-DLL clone with Release-5.5 and Release-5.5.1 (C5_VP_CLONE)'

# the synthetic repository's files: DLL bytes and .modinfo bytes per tag
DLL_A, DLL_B, DLL_B43 = b'fixture DLL A', b'fixture DLL B', b'fixture 43-civ DLL B'
MI = {'cp1': b'<Mod>cp one</Mod>\n', 'vp1': b'<Mod>vp one</Mod>\n', 'vp1b': b'<Mod>vp one, a file more</Mod>\n',
      'cp2': b'<Mod>cp two</Mod>\n', 'vp2': b'<Mod>vp two</Mod>\n', 'eui': b'<Mod>eui</Mod>\n'}


class Scratch:
    root = None

    @classmethod
    def make(cls):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        cls.root = Path(tempfile.mkdtemp(prefix='t5493-', dir=SCRATCH))
        return cls.root

    @classmethod
    def drop(cls):
        if cls.root is None:
            return
        if os.environ.get('C5_KEEP_SCRATCH') == '1':
            print('scratch kept: %s' % cls.root, file=sys.stderr)
        else:
            shutil.rmtree(cls.root, ignore_errors=True)


def write(root: Path, files: dict):
    for rel, b in files.items():
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b)


def synthetic_repo(root: Path) -> Path:
    """Release-1.0: DLL A, cp1 + vp1. Release-1.0a: DLL A again (a data-only re-release), cp1 + vp1b. Release-1.1: DLL
    B and the 43-civ DLL B43, cp2 + vp2 (and a (3a) .modinfo, which the column leaves out). A tag without DLL is no
    row."""
    repo = root / 'repo'
    repo.mkdir()
    git(repo, 'init', '-q')
    git(repo, 'config', 'user.email', 'fixture@example.invalid')
    git(repo, 'config', 'user.name', 'fixture')
    git(repo, 'config', 'core.autocrlf', 'false')
    steps = [
        ('Release-1.0', {CP + '/' + DLL: DLL_A, CP + '/(1) Community Patch (v 1).modinfo': MI['cp1'],
                         VP + '/(2) Vox Populi (v 1).modinfo': MI['vp1'], VP + '/Sub/not-this.modinfo': b'deeper'}),
        ('Release-1.0a', {VP + '/(2) Vox Populi (v 1).modinfo': MI['vp1b']}),
        ('Release-1.1', {CP + '/' + DLL: DLL_B, CP + '/(1) Community Patch (v 1).modinfo': MI['cp2'],
                         VP + '/(2) Vox Populi (v 1).modinfo': MI['vp2'],
                         '(3b) 43 Civs Community Patch/' + DLL: DLL_B43,
                         '(3a) VP - EUI Compatibility Files/(3a) EUI (v 1).modinfo': MI['eui']}),
    ]
    for tag, files in steps:
        write(repo, files)
        git(repo, 'add', '-A')
        git(repo, 'commit', '-q', '-m', tag)
        git(repo, 'tag', tag)
    write(repo, {VP + '/(2) Vox Populi (v 1).modinfo': b'<Mod>development</Mod>\n'})
    git(repo, 'commit', '-q', '-am', 'development data after the last release')
    return repo


def rows(text):
    return [ln.split('\t') for ln in text.splitlines() if ln and not ln.startswith('#')]


class GeneratorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Scratch.make()
        cls.repo = synthetic_repo(cls.root)
        cls.text = vp_releases.table(cls.repo)

    @classmethod
    def tearDownClass(cls):
        Scratch.drop()

    def test_header_names_the_sixth_column(self):
        self.assertIn('# sha256\tsize\trelease\tmajor_civs\tlink\tmodinfo\n', self.text)

    def test_rows_carry_the_modinfo_of_every_tag_with_the_dll(self):
        got = {r[0]: r for r in rows(self.text)}
        self.assertEqual(sorted(got), sorted([sha(DLL_A), sha(DLL_B), sha(DLL_B43)]))
        for r in got.values():
            self.assertEqual(len(r), 6, r)
        a = got[sha(DLL_A)]
        self.assertEqual(a[2], 'Release-1.0')   # the first tag names the row, as before
        # Release-1.0a has DLL A too: its (2) .modinfo is a release's for DLL A as well; sorted; no deeper .modinfo
        self.assertEqual(a[5], ','.join(sorted([sha(MI['cp1']), sha(MI['vp1']), sha(MI['vp1b'])])))
        b, b43 = got[sha(DLL_B)], got[sha(DLL_B43)]
        self.assertEqual((b[2], b[3], b43[2], b43[3]), ('Release-1.1', '22', 'Release-1.1', '43'))
        want = ','.join(sorted([sha(MI['cp2']), sha(MI['vp2'])]))   # (3a)'s left out; the 43-civ row the same
        self.assertEqual((b[5], b43[5]), (want, want))

    def test_development_data_is_in_no_row(self):
        dev = sha(b'<Mod>development</Mod>\n')
        self.assertNotIn(dev, self.text)

    def test_read_table_reads_six_and_five_columns(self):
        p = self.root / 'six.tsv'
        p.write_text(self.text, encoding='utf-8')
        t = vp_releases.read_table(p)
        self.assertEqual(t[sha(DLL_B)]['modinfo'], {sha(MI['cp2']), sha(MI['vp2'])})
        old = self.root / 'five.tsv'
        old.write_text('# old\n' + '\t'.join([sha(DLL_A), '13', 'Release-1.0', '22', 'L']) + '\n', encoding='utf-8')
        self.assertIsNone(vp_releases.read_table(old)[sha(DLL_A)]['modinfo'])


class DataCheckTests(unittest.TestCase):
    """The rule the installer and the report apply: every .modinfo directly in (1) and in its sibling (2) folder must
    be one of the row's."""

    def setUp(self):
        self.root = Scratch.make()

    def tearDown(self):
        Scratch.drop()

    def tree(self, cp_mi, vp_mi, dll=DLL_B, extra=None):
        mods = self.root / 'MODS'
        files = {CP + '/' + DLL: dll}
        if cp_mi is not None:
            files[CP + '/(1) Community Patch (v 1).modinfo'] = cp_mi
        if vp_mi is not None:
            files[VP + '/(2) Vox Populi (v 1).modinfo'] = vp_mi
        files['(3a) VP - EUI Compatibility Files/(3a) EUI (v 1).modinfo'] = b'any eui'   # not checked
        files.update(extra or {})
        write(mods, files)
        return mods / CP

    def table(self):
        p = self.root / 'vt.tsv'
        p.write_text(vp_releases.HEADER + '\t'.join(
            [sha(DLL_B), str(len(DLL_B)), 'Release-1.1', '22', 'L', ','.join(sorted([sha(MI['cp2']), sha(MI['vp2'])]))])
            + '\n', encoding='utf-8')
        return p

    def test_release_data_pass(self):
        cp = self.tree(MI['cp2'], MI['vp2'])
        found = vp_releases.installed_modinfo(cp)
        self.assertEqual(len(found), 2, found)
        self.assertEqual(vp_releases.data_check({sha(MI['cp2']), sha(MI['vp2'])}, found), ('release', []))
        rc, lines = vp_releases.installed_report(cp, self.table())
        self.assertEqual(rc, 0, lines)
        self.assertEqual(lines[-1], 'data: the files of Release-1.1')

    def test_development_data_are_named(self):
        cp = self.tree(MI['cp2'], b'<Mod>development</Mod>\n')
        verdict, bad = vp_releases.data_check({sha(MI['cp2']), sha(MI['vp2'])}, vp_releases.installed_modinfo(cp))
        self.assertEqual(verdict, 'development')
        self.assertEqual([Path(p).name for p in bad], ['(2) Vox Populi (v 1).modinfo'])
        rc, lines = vp_releases.installed_report(cp, self.table())
        self.assertEqual(rc, 1, lines)
        self.assertIn('development data, not a release', lines[-1])
        self.assertIn("NOT the release's", '\n'.join(lines))

    def test_community_patch_only_checks_one(self):
        cp = self.tree(MI['cp2'], None)
        self.assertEqual(vp_releases.data_check({sha(MI['cp2']), sha(MI['vp2'])}, vp_releases.installed_modinfo(cp)),
                         ('release', []))

    def test_unchecked_without_hashes_or_files(self):
        cp = self.tree(None, None)
        self.assertEqual(vp_releases.data_check({'x'}, vp_releases.installed_modinfo(cp))[0], 'unchecked')
        self.assertEqual(vp_releases.data_check(None, {'p': 'x'})[0], 'unchecked')

    def test_unknown_dll(self):
        cp = self.tree(MI['cp2'], MI['vp2'], dll=b'another DLL')
        rc, lines = vp_releases.installed_report(cp, self.table())
        self.assertEqual(rc, 1, lines)
        self.assertIn('not a DLL of a Vox Populi release', lines[-1])


@unittest.skipUnless(HAVE_CLONE, WHY_CLONE)
class RealTagTests(unittest.TestCase):
    """The committed table on the real tags: 5.5.1's rows name 5.5.1's .modinfo files, never master's after #13736."""

    def test_committed_table_is_the_generators(self):
        r = subprocess.run([sys.executable, '-I', str(INST / 'vp_releases.py'), '--fork', str(CLONE), '--check'],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_5_5_1_rows(self):
        t = vp_releases.read_table()
        for h in (SHA_551_DLL22, SHA_551_DLL43):
            self.assertEqual(t[h]['release'], 'Release-5.5.1')
            self.assertEqual(t[h]['modinfo'], {SHA_551_CP, SHA_551_VP})
            self.assertNotIn(SHA_MASTER_VP, t[h]['modinfo'])

    def test_5_5_rows_differ_from_5_5_1(self):
        t = vp_releases.read_table()
        r55 = [r for r in t.values() if r['release'] == 'Release-5.5']
        self.assertEqual(len(r55), 2)
        for r in r55:
            self.assertEqual(len(r['modinfo']), 2)
            self.assertFalse(r['modinfo'] & {SHA_551_CP, SHA_551_VP})

    def test_every_row_since_1_0_has_hashes_or_a_dash(self):
        for ln in (INST / 'vp_releases.tsv').read_text(encoding='utf-8').splitlines():
            if ln and not ln.startswith('#'):
                p = ln.split('\t')
                self.assertEqual(len(p), 6, ln[:80])
                self.assertTrue(p[5] == '-' or all(len(x) == 64 for x in p[5].split(',')), ln[:80])


if __name__ == '__main__':
    unittest.main()
