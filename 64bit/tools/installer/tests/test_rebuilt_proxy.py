"""Ticket 6054: build_installer.py --rebuilt-proxy, a proxy built again after the release journeys, bound to its hashes (rebuilt_proxy.py).

    python -I -X utf8 -m pytest -q -p no:cacheprovider tools/installer/tests/test_rebuilt_proxy.py

In-process as test_thin_refused.py: --stage-only (nothing compiled), test_installer.py's synthetic work folders, the D162 check and the Vox
Populi lookup replaced. The replaced check notes which proxy stood in the staged folder when it was asked: it must be the played one.
Nothing of the game or of Vox Populi is used."""
from __future__ import annotations

import contextlib
import importlib.util
import io
import json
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

SOURCE = ['--source-repo', 'https://example.invalid/the/source.git', '--source-commit', 'c' * 40]
OPTIONS = {'Renderer': {'ServerUnits': 1}, 'Performance': {'AiUpdateTickMs': 0}}
NAME, D = '0.9b9', 'D900'
SAYS = f'journeys played on another build; proxy built again, on the owner\'s word ({D})'
NOTE = 'the test games were played on the build before this file.'
THREE = ('CvGameCore_Expansion2.dll', 'shell_composite.sha256', 'VP64-NOTICE.txt')


class RebuiltProxyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ti.SCRATCH_ROOT.mkdir(parents=True, exist_ok=True)
        cls.tmp = Path(tempfile.mkdtemp(prefix='t6054r-', dir=ti.SCRATCH_ROOT))
        cls.addClassCleanup(shutil.rmtree, cls.tmp, ignore_errors=True)
        kw = dict(composite=True, shell_config='i3', options=OPTIONS)
        cls.work = {'std': ti.make_work(cls.tmp / 'w22', 22, ti.VP_STD, **kw), 'm43': ti.make_work(cls.tmp / 'w43', 43, ti.VP_M43, **kw)}
        spec = importlib.util.spec_from_file_location('build_installer_6054', INST / 'build_installer.py')
        cls.bi = importlib.util.module_from_spec(spec)
        sys.modules['build_installer_6054'] = cls.bi
        spec.loader.exec_module(cls.bi)
        cls.n = 0
        cls.new = {}
        for v in ('std', 'm43'):
            cls.new[v] = cls.tmp / f'new-{v}.dll'
            cls.new[v].write_bytes(ti.pe(0x14C, b'the proxy built again ' + v.encode()))
        rc, txt, _rec, _seen, out = cls.run_build([])      # the played release file, as every release is made
        assert rc == 0, txt
        cls.played = out / 'payload'
        old = {v: ti.sha_file(cls.played / v / THREE[0]) for v in cls.new}
        cls.good = {'format': 1, 'release': NAME, 'decision': D, 'record': SAYS, 'notice': NOTE,
                    'proxy': {v: {'played': old[v], 'rebuilt': ti.sha_file(p)} for v, p in cls.new.items()},
                    'files': {k: h for k, h in cls.tree(cls.played).items() if k.split('/', 1)[1] not in THREE}}

    @staticmethod
    def tree(root):
        return {p.relative_to(root).as_posix(): ti.sha_file(p) for p in root.rglob('*') if p.is_file()}

    @classmethod
    def run_build(cls, extra, art=0, name=NAME, both=True, harm=None):
        """(exit code, text, build record, [(variant folder, the staged proxy when the check was asked)], out folder)"""
        cls.n += 1
        out, bi, seen = cls.tmp / f'o{cls.n:02d}', cls.bi, []

        def fake_art(work, folder=None):
            if folder is not None:
                seen.append((Path(folder).name, ti.sha_file(Path(folder) / THREE[0])))
                if harm:
                    harm(Path(folder))
            return art, ['the replaced check']
        saved, buf = (bi.art_check, bi.vp_of), io.StringIO()
        bi.art_check, bi.vp_of = fake_art, lambda std, rows: ('9.9.9', ti.LINK + ti.RELEASE)
        try:
            with contextlib.redirect_stdout(buf):
                rc = bi.main(['--work', str(cls.work['std']), *(['--work43', str(cls.work['m43'])] if both else []), '--out', str(out), '--stage-only',
                              '--release-name', name, *SOURCE, *extra])
        finally:
            bi.art_check, bi.vp_of = saved
        rec = out / 'build-record.json'
        return rc, buf.getvalue(), json.loads(rec.read_text(encoding='utf-8')) if rec.is_file() else None, seen, out

    def args(self, decision=D, dlls=('std', 'm43'), **change):
        f = self.tmp / f'binding-{self.n}.json'
        f.write_text(json.dumps({**self.good, **change}), encoding='utf-8')
        out = ['--rebuilt-proxy', str(f), decision]
        for v in dlls:
            out += ['--rebuilt-proxy-dll', v, str(self.new[v])]
        return out

    def refused(self, want, extra, **kw):
        rc, txt, rec, _seen, _out = self.run_build(extra, **kw)
        self.assertEqual(rc, 4, txt)
        self.assertIn(want, txt)
        self.assertIsNone(rec)

    def test_the_bound_pair_goes_in_after_the_check(self):
        rc, txt, rec, seen, out = self.run_build(self.args())
        self.assertEqual(rc, 0, txt)
        self.assertEqual(sorted(seen), sorted((v, p['played']) for v, p in self.good['proxy'].items()))      # the check saw the played build
        a, b = self.tree(self.played), self.tree(out / 'payload')
        self.assertEqual({k for k in set(a) | set(b) if a.get(k) != b.get(k)}, {f'{v}/{n}' for v in self.new for n in THREE})
        for v, p in self.good['proxy'].items():
            self.assertEqual(b[f'{v}/{THREE[0]}'], p['rebuilt'])
            self.assertIn(p['rebuilt'], (out / 'payload' / v / THREE[1]).read_text())
            note = (out / 'payload' / v / THREE[2]).read_text(encoding='utf-8')
            self.assertEqual(note.count(NOTE), 1)
            self.assertNotIn(D, note)
            self.assertIn(f"FileRows.Add('{v}|{THREE[0]}|{p['rebuilt']}')", (out / 'payload.iss').read_text(encoding='utf-8-sig'))
        self.assertEqual((rec['rebuilt_proxy']['says'], rec['rebuilt_proxy']['other_files_equal']), (SAYS, len(self.good['files'])))
        self.assertIn(SAYS, txt)

    def test_without_the_switch_nothing_changes(self):
        rc, txt, rec, _seen, out = self.run_build([])
        self.assertEqual((rc, 'rebuilt_proxy' in rec), (0, False), txt)
        self.assertEqual(self.tree(out / 'payload'), self.tree(self.played))
        self.assertNotIn('How this file was checked', (out / 'notice.txt').read_text(encoding='utf-8'))

    def test_a_failing_d162_check_still_refuses(self):
        self.refused('D162: take_release.py', self.args(), art=10)

    def test_no_or_another_decision(self):
        self.refused('must be the number of the decision', self.args(decision='yes'))
        self.refused('stands on D900, not on D901', self.args(decision='D901'))
        self.refused('must name D900', self.args(record='no number here'))
        self.refused('without a decision number', self.args(notice=NOTE + ' D900'))

    def test_a_wrong_hash(self):
        for v in ('std', 'm43'):
            for what in ('played', 'rebuilt'):
                p = json.loads(json.dumps(self.good['proxy']))
                p[v][what] = '0' * 64
                with self.subTest(v=v, what=what):
                    self.refused(f'the {what} proxy of {v}', self.args(proxy=p))

    def test_another_staged_file(self):
        def harm(folder):
            if folder.name == 'm43':
                (folder / 'vp64helper.exe').write_bytes(b'another helper')
        self.refused("1 staged files are not the played release file's: m43/vp64helper.exe", self.args(), harm=harm)
        self.refused("1 staged files are not the played release file's: std/more.txt", self.args(), harm=lambda f: (f.name == 'std') and (f / 'more.txt').write_bytes(b'x'))
        self.refused("1 staged files are not the played release file's: std/gone", self.args(files={**self.good['files'], 'std/gone': '0' * 64}))

    def test_one_variant_alone(self):
        self.refused('every variant or none', self.args(dlls=('m43',)))
        self.refused('every variant or none', self.args(dlls=('std',)))
        self.refused('every variant or none', self.args(proxy={'m43': self.good['proxy']['m43']}, dlls=('m43',)))
        self.refused('every variant or none', self.args(), both=False)
        self.refused('given twice', self.args(dlls=('m43', 'm43')))

    def test_another_release_a_test_build_a_dll_alone(self):
        self.refused('it is for the release 0.9b9, not for 0.9b9h1', self.args(), name='0.9b9h1')
        self.refused('--rebuilt-proxy with --test-build', self.args() + ['--test-build'])
        self.refused('--rebuilt-proxy-dll without --rebuilt-proxy', ['--rebuilt-proxy-dll', 'std', str(self.new['std'])])
        self.refused('not a format 1 file', self.args(format=2))


if __name__ == '__main__':
    unittest.main()
