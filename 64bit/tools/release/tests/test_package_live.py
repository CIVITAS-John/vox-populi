"""Tests of ticket 5722 (epic 5672): server.exe --write-options-live, build_installer.py's run of it and package.py's
"live" and "multiplayer" fields (release-builds.md 37.2), and the top-level "file_changes_dlls" (5723's P1, lead-5672).

Offline (hermetic, synthetic inputs only, no compile; the fake --out folder is test_package_writer.make_out's):

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q tools/release/tests/test_package_live.py

Desk step (compiles; only in a desk entry, desk_slots first; never collected by pytest): builds the stand-in server.exe
(tools/installer/tests/standin_server.cpp, linked with the REAL server/src/srv_write_options.cpp and
options/src/vp64_options.cpp) once from this tree and once with main's srv_write_options.cpp and .h (the option table
this tree's in both), and checks the verbs:

    python -I tools/release/tests/test_package_live.py --desk --work C:/c5-64bit-work/5722/desk [--base main]

It prints one line per check and ends with "DESK RESULT PASS" (exit 0) or "DESK RESULT FAIL n" (exit 1).
"""
import contextlib
import hashlib
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent.parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / 'tools' / 'installer'))
import package  # noqa: E402
import test_package_writer as w  # noqa: E402
import build_installer as bi  # noqa: E402

LIVE = 'options-live.tsv'
LIVE_TEXT = '0\tServerRenderer\tC\tpicture only\n1\tBakedRadius\tB\tpicture only\n' \
            '2\tEnableBugfixes\tA\tmust match\n3\tFixThing\tD\tunknown\nt0\tLogPrefix\tE\tpicture only\n'


def put_live(out: Path, text=LIVE_TEXT, variants=('std', 'm43')):
    for v in variants:
        (out / 'options' / v / LIVE).write_bytes(text.encode('utf-8'))


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='pkg5722-'))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.out = w.make_out(self.tmp)

    def doc(self):
        return json.loads((self.out / package.MANIFEST).read_text(encoding='utf-8'))

    def refused(self, needle):
        before = w.tree_hashes(self.out)
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 4, txt)
        self.assertIn('package: REFUSED:', txt)
        self.assertIn(needle, txt)
        self.assertEqual(w.tree_hashes(self.out), before, 'a refusal writes nothing')


class LiveFields(Base):
    def test_fields_from_the_live_file(self):
        put_live(self.out)
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 0, txt)
        self.assertNotIn('LOUD', txt)
        got = {o['key']: (o['live'], o['multiplayer']) for o in self.doc()['options']}
        self.assertEqual(got, {'ServerRenderer': ('C', 'picture only'), 'BakedRadius': ('B', 'picture only'),
                               'EnableBugfixes': ('A', 'must match'), 'FixThing': ('D', 'unknown'),
                               'LogPrefix': ('E', 'picture only')})
        first = (self.out / package.MANIFEST).read_bytes()
        self.assertEqual(w.run(self.out)[0], 0)
        self.assertEqual((self.out / package.MANIFEST).read_bytes(), first)

    def test_without_the_file_no_fields_and_loud(self):
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 0, txt)
        self.assertIn('package: LOUD: no options\\<variant>\\options-live.tsv', txt)
        for o in self.doc()['options']:
            self.assertNotIn('live', o)
            self.assertNotIn('multiplayer', o)

    def test_no_live_fields_in_the_record_names_it_in_the_json(self):
        # epic 5672 (MC #54422): build_installer --no-live-fields writes the reason into build-record.json
        p = self.out / 'build-record.json'
        rec = json.loads(p.read_text(encoding='utf-8'))
        rec['no_live_fields'] = 'hotfix on the 5686 takes'
        p.write_text(json.dumps(rec, indent=1) + '\n', encoding='utf-8')
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 0, txt)
        rel = self.doc()['release']
        self.assertIs(rel['live_fields'], False)
        self.assertEqual(rel['live_fields_why'], 'hotfix on the 5686 takes')
        for o in self.doc()['options']:
            self.assertNotIn('live', o)

    def test_a_normal_build_has_no_live_fields_key(self):
        put_live(self.out)
        self.assertEqual(w.run(self.out)[0], 0)
        self.assertNotIn('live_fields', self.doc()['release'])

    def test_one_variant_only(self):
        put_live(self.out, variants=('std',))
        self.refused('every variant or none')

    def test_variants_differ(self):
        put_live(self.out)
        put_live(self.out, LIVE_TEXT.replace('D\tunknown', 'D\tmust match'), variants=('m43',))
        self.refused('differs from the std variant')

    def test_a_row_missing(self):
        put_live(self.out, LIVE_TEXT.split('t0')[0])
        self.refused('has 4 rows, the schema 5')

    def test_a_row_of_another_key(self):
        put_live(self.out, LIVE_TEXT.replace('3\tFixThing', '3\tFixOther'))
        self.refused('the schema\'s row 4 is 3 FixThing')

    def test_rows_out_of_order(self):
        lines = LIVE_TEXT.splitlines(True)
        put_live(self.out, ''.join([lines[1], lines[0]] + lines[2:]))
        self.refused('the schema\'s row 1 is 0 ServerRenderer')

    def test_unsorted_group(self):
        put_live(self.out, LIVE_TEXT.replace('B\tpicture', '?\tpicture'))
        self.refused('has the live group \'?\'')

    def test_unknown_multiplayer_name(self):
        put_live(self.out, LIVE_TEXT.replace('A\tmust match', 'A\t?'))
        self.refused('has the multiplayer rule \'?\'')

    def test_crlf(self):
        put_live(self.out, LIVE_TEXT.replace('\n', '\r\n'))
        self.refused('LF line ends expected')


class ChangeDlls(Base):
    def test_the_dll_lines_in_order(self):
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 0, txt)
        self.assertEqual(self.doc()['file_changes_dlls'], [w.X86['std'], w.X86['m43']])

    def test_no_vpfix_no_field(self):
        shutil.rmtree(self.out / 'payload' / 'vpfix')
        w.rewrite_record(self.out, lambda r: r.__setitem__('payload', w.record_payload(self.out)))
        rc, txt = w.run(self.out)
        self.assertEqual(rc, 0, txt)
        doc = self.doc()
        self.assertNotIn('file_changes_dlls', doc)
        self.assertEqual(doc['file_changes'], [])

    def _retable(self, edit):
        p = self.out / 'payload' / 'vpfix' / 'vpfix.tsv'
        p.write_bytes(edit(p.read_bytes().decode('utf-8')).encode('utf-8'))
        w.rewrite_record(self.out, lambda r: r.__setitem__('payload', w.record_payload(self.out)))

    def test_no_dll_line(self):
        self._retable(lambda t: '\r\n'.join(ln for ln in t.split('\r\n') if not ln.startswith('dll\t')))
        self.refused('names no dll line')

    def test_a_dll_line_not_a_hash(self):
        self._retable(lambda t: t.replace('dll\t' + w.X86['m43'], 'dll\txyz'))
        self.refused('a dll line that is not')

    def test_a_dll_twice(self):
        self._retable(lambda t: t.replace('dll\t' + w.X86['m43'], 'dll\t' + w.X86['std'].upper()))
        self.refused('is named twice')


class FakeServer:
    """subprocess.run for build_installer.run_options_live: answers as a server.exe with (new=True) or without the verb,
    writing the files a real one writes."""

    def __init__(self, new=True, schema=None, rc=None, live=LIVE_TEXT):
        self.new, self.schema, self.rc, self.live, self.calls = new, schema, rc, live, []

    def __call__(self, argv, cwd=None, **kw):
        self.calls.append(argv)
        args = argv[1:]
        if self.rc is not None:
            return subprocess.CompletedProcess(argv, self.rc, b'', b'server: something else\n')
        if not self.new and '--write-options-live' in args:
            return subprocess.CompletedProcess(argv, 2, b'', b'server: the options verbs take no other argument\n'
                                               b'usage: ...\n')
        a = dict(zip(args[::2], args[1::2]))
        Path(a['--write-options-schema']).write_bytes(self.schema if self.schema is not None else
                                                     (Path(cwd) / 'options-schema.tsv').read_bytes())
        Path(a['--write-options-live']).write_bytes(self.live.encode('utf-8'))
        return subprocess.CompletedProcess(argv, 0, b'', b'')


class InstallerRun(unittest.TestCase):
    """build_installer.py's call of the verb (run_options_live, options_live) with a stand-in for the server process."""

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='bi5722-'))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.payload, self.out = self.tmp / 'payload', self.tmp / 'out'
        self.works = {'std': None, 'm43': None}
        for v in self.works:
            w.put(self.payload, f'{v}/VP64/VP64Server.exe', b'server')
            w.put(self.out, f'options/{v}/options-schema.tsv', w.SCHEMA)
        self._run = bi.subprocess.run
        self.addCleanup(setattr, bi.subprocess, 'run', self._run)

    def use(self, fake):
        bi.subprocess.run = fake
        return fake

    def call(self, test_build, why=None):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rec = bi.options_live(self.payload, self.works, self.out, test_build, why)
        return rec, buf.getvalue()

    def test_a_server_with_the_verb(self):
        fake = self.use(FakeServer())
        rec, txt = self.call(False)
        self.assertEqual(rec, {'file': LIVE, 'sha256': hashlib.sha256(LIVE_TEXT.encode()).hexdigest()})
        self.assertEqual(txt, '')
        for v in self.works:
            self.assertEqual((self.out / 'options' / v / LIVE).read_text(encoding='utf-8'), LIVE_TEXT)
            self.assertFalse((self.out / 'options' / v / bi.LIVE_CHECK_FILE).exists())
        a = fake.calls[0]
        self.assertEqual(a[0], str(self.payload / 'std' / 'VP64' / 'VP64Server.exe'))
        self.assertEqual(a[1], '--write-options-schema', 'always beside the schema verb (an older server: exit 2)')
        self.assertEqual(a[3], '--write-options-live')

    def test_a_server_without_the_verb_test_build(self):
        self.use(FakeServer(new=False))
        rec, txt = self.call(True)
        self.assertIsNone(rec)
        self.assertIn('build_installer: LOUD: the staged server.exe has no --write-options-live', txt)
        for v in self.works:
            self.assertFalse((self.out / 'options' / v / LIVE).exists())

    def test_a_server_without_the_verb_release(self):
        self.use(FakeServer(new=False))
        with self.assertRaises(bi.Refused) as c:
            self.call(False)
        self.assertIn('has no --write-options-live (ticket 5722)', str(c.exception))

    def test_no_live_fields_lets_a_release_go_on(self):
        # epic 5672 (MC #54422): a hotfix on a take older than 5722, with the reason
        self.use(FakeServer(new=False))
        rec, txt = self.call(False, 'hotfix on the 5686 takes')
        self.assertIsNone(rec)
        self.assertIn('build_installer: LOUD: --no-live-fields:', txt)
        self.assertIn('hotfix on the 5686 takes', txt)
        for v in self.works:
            self.assertFalse((self.out / 'options' / v / LIVE).exists())

    def test_no_live_fields_with_a_server_that_has_the_verb_is_refused(self):
        self.use(FakeServer())
        with self.assertRaises(bi.Refused) as c:
            self.call(False, 'not needed')
        self.assertIn('--no-live-fields, but the staged server.exe has --write-options-live', str(c.exception))

    def test_no_live_fields_with_a_test_build_or_no_reason_is_exit_4(self):
        for argv, needle in ((['--test-build', '--no-live-fields', 'x'], 'for release builds only'),
                             (['--no-live-fields', '  '], 'needs the reason')):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = bi.main(['--work', str(self.tmp / 'nowork'), '--out', str(self.tmp / 'o-new')] + argv)
            self.assertEqual(rc, 4, buf.getvalue())
            self.assertIn('build_installer: REFUSED: --no-live-fields', buf.getvalue())
            self.assertIn(needle, buf.getvalue())
            self.assertFalse((self.tmp / 'o-new').exists(), 'a refusal at the start writes nothing')

    def test_a_release_refusal_is_exit_4(self):
        self.use(FakeServer(new=False))
        orig = bi.build

        def build(a):
            return bi.options_live(self.payload, self.works, self.out, False)
        bi.build = build
        self.addCleanup(setattr, bi, 'build', orig)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = bi.main(['--work', 'x', '--out', str(self.tmp / 'o')])
        self.assertEqual(rc, 4)
        self.assertIn('build_installer: REFUSED: the staged server.exe has no --write-options-live', buf.getvalue())

    def test_another_exit(self):
        self.use(FakeServer(rc=1))
        with self.assertRaises(bi.Refused) as c:
            self.call(True)
        self.assertIn('exit 1 (server: something else)', str(c.exception))

    def test_schema_beside_differs(self):
        self.use(FakeServer(schema=b'other\n'))
        with self.assertRaises(bi.Refused) as c:
            self.call(True)
        self.assertIn('the schema written beside --write-options-live differs', str(c.exception))

    def test_variants_differ(self):
        fake = FakeServer()
        texts = iter([LIVE_TEXT, LIVE_TEXT.replace('A\tmust', 'B\tmust')])

        def run(argv, cwd=None, **kw):
            fake.live = next(texts)
            return fake(argv, cwd=cwd, **kw)
        self.use(run)
        with self.assertRaises(bi.Refused) as c:
            self.call(True)
        self.assertIn('gives another options-live.tsv', str(c.exception))

    def test_one_variant_without(self):
        calls = iter([FakeServer(), FakeServer(new=False)])
        self.use(lambda argv, cwd=None, **kw: next(calls)(argv, cwd=cwd, **kw))
        with self.assertRaises(bi.Refused) as c:
            self.call(True)
        self.assertIn('one build of the server per installer', str(c.exception))

    def test_the_call_follows_the_options_page(self):
        src = (REPO / 'tools' / 'installer' / 'build_installer.py').read_text(encoding='utf-8')
        page = src.index('optdata, opt_rec = options_page(payload, works, out, config)')
        live = src.index('live_rec = options_live(payload, works, out, a.test_build, a.no_live_fields)')
        self.assertLess(page, live)
        self.assertLess(live, src.index("(out / 'SHA256SUMS.txt').write_text("))


# ------------------------------------------------------------------------------------------------- desk step

def desk(work: Path, base: str) -> int:
    """The compile and the runs of the verb (module doc). Every output under work."""
    clang = Path('C:/Program Files/LLVM/bin/clang++.exe')
    if work.exists() and any(work.iterdir()):
        print(f'desk: {work} exists and is not empty')
        return 2
    bad = []

    def check(ok, what):
        print(f'desk: {"PASS" if ok else "FAIL"} {what}', flush=True)
        if not ok:
            bad.append(what)

    def compile_to(tree: Path, exe: Path):
        # the server verbs' files from tree, the option table always this tree's: only the verb code differs
        r = subprocess.run([str(clang), '-O1', '-std=c++14', '-I', str(REPO / 'options' / 'include'),
                            '-I', str(tree / 'server' / 'src'), str(REPO / 'tools' / 'installer' / 'tests' / 'standin_server.cpp'),
                            str(tree / 'server' / 'src' / 'srv_write_options.cpp'),
                            str(REPO / 'options' / 'src' / 'vp64_options.cpp'), '-o', str(exe)],
                           capture_output=True, text=True)
        check(r.returncode == 0, f'clang++ {exe} ({(r.stdout + r.stderr).strip()[-200:]})')

    def run(exe: Path, *a, cwd: Path):
        cwd.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([str(exe)] + [str(x) for x in a], cwd=str(cwd), capture_output=True)
        return r.returncode, (r.stdout + r.stderr).decode('utf-8', 'replace')

    work.mkdir(parents=True, exist_ok=True)
    old_tree = work / 'base-tree'
    for f in ('server/src/srv_write_options.cpp', 'server/src/srv_write_options.h'):
        r = subprocess.run(['git', '-C', str(REPO), 'show', f'{base}:{f}'], capture_output=True)
        check(r.returncode == 0, f'git show {base}:{f}')
        (old_tree / f).parent.mkdir(parents=True, exist_ok=True)
        (old_tree / f).write_bytes(r.stdout)
    new_exe, old_exe = work / 'new' / 'server.exe', work / 'base' / 'server.exe'
    new_exe.parent.mkdir(parents=True)
    old_exe.parent.mkdir(parents=True)
    compile_to(REPO, new_exe)
    compile_to(old_tree, old_exe)
    if bad:
        print(f'DESK RESULT FAIL {len(bad)}')
        return 1
    # the two existing verbs byte-equal to the base's verb code (both linked with this tree's option table)
    rn, _ = run(new_exe, '--write-options', 'a.ini', '--write-options-schema', 's.tsv', cwd=work / 'r-new')
    ro, _ = run(old_exe, '--write-options', 'a.ini', '--write-options-schema', 's.tsv', cwd=work / 'r-old')
    check(rn == 0 and ro == 0, f'both verbs exit 0 (new {rn}, base {ro})')
    for f in ('a.ini', 's.tsv'):
        same = (work / 'r-new' / f).read_bytes() == (work / 'r-old' / f).read_bytes()
        check(same, f'{f} byte-equal to the base\'s verb code ({base})')
    # the new verb alone, and with the other two
    rc, said = run(new_exe, '--write-options-live', 'l.tsv', cwd=work / 'r-live')
    check(rc == 0, f'--write-options-live alone exit 0 ({said.strip()[:120]})')
    rc, said = run(new_exe, '--write-options', 'a.ini', '--write-options-schema', 's.tsv', '--write-options-live',
                   'l.tsv', cwd=work / 'r-all')
    check(rc == 0, f'all three verbs exit 0 ({said.strip()[:120]})')
    check((work / 'r-all' / 'l.tsv').read_bytes() == (work / 'r-live' / 'l.tsv').read_bytes(), 'l.tsv the same both ways')
    check((work / 'r-all' / 's.tsv').read_bytes() == (work / 'r-new' / 's.tsv').read_bytes(), 's.tsv the same both ways')
    schema = (work / 'r-all' / 's.tsv').read_text(encoding='utf-8').split('\n')[:-1]
    live = (work / 'r-all' / 'l.tsv').read_text(encoding='utf-8')
    rows = live.split('\n')[:-1]
    check(live.endswith('\n') and '\r' not in live, 'l.tsv LF, the last line ended')
    check([r.split('\t')[:2] for r in rows] == [[s.split('\t')[0], s.split('\t')[2]] for s in schema],
          f'l.tsv has the schema\'s rows in its order ({len(rows)} rows, schema {len(schema)})')
    check(all(len(r.split('\t')) == 4 and r.split('\t')[2] in package.LIVE_LETTERS
              and r.split('\t')[3] in package.MULTIPLAYER_NAMES for r in rows), 'every row a known letter and name')
    # usage errors exit 2 and write nothing
    for args, needle in ((('--write-options-live',), 'a verb without its path'),
                         (('--write-options-live', 'x.tsv', '--write-options-live', 'y.tsv'), 'a verb given twice'),
                         (('--write-options-live', 'x.tsv', '--bogus'), 'take no other argument')):
        d = work / ('r-usage-' + str(len(args)))
        rc, said = run(new_exe, *args, cwd=d)
        check(rc == 2 and needle in said and not any(d.iterdir()), f'{" ".join(args)}: exit {rc}, "{needle}", no file')
    # the base server (no verb): the call build_installer makes answers exit 2, nothing written
    d = work / 'r-base-live'
    rc, said = run(old_exe, '--write-options-schema', 's.tsv', '--write-options-live', 'l.tsv', cwd=d)
    check(rc == 2 and 'take no other argument' in said and not any(d.iterdir()),
          f'the base server.exe answers build_installer\'s call with exit {rc} ("take no other argument"), no file')
    # build_installer's own functions on both
    for name, exe, want_none in (('new', new_exe, False), ('base', old_exe, True)):
        vd = work / f'bi-{name}' / 'payload'
        (vd / 'VP64').mkdir(parents=True)
        shutil.copyfile(exe, vd / 'VP64' / 'VP64Server.exe')
        rd = work / f'bi-{name}' / 'options'
        rd.mkdir()
        shutil.copyfile(work / 'r-new' / 's.tsv', rd / 'options-schema.tsv')
        try:
            text = bi.run_options_live(vd, rd)
            check((text is None) == want_none, f'build_installer.run_options_live on the {name} server: '
                                               f'{"None" if text is None else str(len(text)) + " chars"}')
        except bi.Refused as e:
            check(False, f'build_installer.run_options_live on the {name} server refused: {e}')
    print(f'DESK RESULT {"PASS" if not bad else f"FAIL {len(bad)}"}')
    return 1 if bad else 0


if __name__ == '__main__':
    if '--desk' in sys.argv:
        import argparse
        ap = argparse.ArgumentParser()
        ap.add_argument('--desk', action='store_true')
        ap.add_argument('--work', required=True)
        ap.add_argument('--base', default='main')
        a = ap.parse_args()
        sys.exit(desk(Path(a.work), a.base))
    unittest.main()
