"""Hermetic tests of tools/release/package.py (ticket 5721, epic 5672): vp64-package.json and the package zips from an
installer's --out folder (release-builds.md section 37). Every input is synthetic and made here in a temporary folder
(a fake .exe, payload, options files, build record); the build table and the helper's key table come from
tools/release/tests/data/package/tools-tree/ (--tools-tree). Nothing of the game or the EXE is used (D83).

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q tools/release/tests/test_package_writer.py
"""
import contextlib
import hashlib
import io
import json
import shutil
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import package  # noqa: E402

TOOLS_TREE = HERE / 'data' / 'package' / 'tools-tree'
RELEASE = '0.9b1'
VP = '5.5.1'
EXE = f'VP64-Patch-{RELEASE}-for-VP{VP}-TEST.exe'
X86 = {'std': 'a' * 64, 'm43': 'b' * 64}
VPPROXY = ('# vpproxy.ini (fixture)\r\nmode=on\r\nfallback_dll=CvGameCore_Expansion2_x86.dll\r\nx64_dir=VP64\r\n'
           'pack=1\r\n')
SCHEMA = '\n'.join('\t'.join(r) for r in [
    ['0', 'Renderer', 'ServerRenderer', '0', '0', '1', '0', '-', 'Server draws the terrain',
     'The server draws the terrain.'],
    ['1', 'Renderer', 'BakedRadius', '-1', '-1', '128', '0', '-', 'Baked tile radius',
     'How far tiles are baked.\\n  -1 = the whole map\\n  0 to 128 = that many tiles'],
    ['2', 'Extras', 'EnableBugfixes', '1', '0', '1', '1', '-', 'Bug fixes', 'Turns the bug fixes on.'],
    ['3', 'Extras', 'FixThing', '1', '0', '1', '2', '-', 'Fix a thing',
     'Fixes a thing; needs EnableBugfixes = 1.'],
    ['t0', 'Logs', 'LogPrefix', 'vp64', '-', '-', '-', '-', 'Log prefix', 'The prefix of the log lines.'],
]) + '\n'
DEFAULT_INI = '\r\n'.join([
    '; VP64Options.ini (fixture).', '',
    '[Renderer]', '',
    '; The server draws the terrain.', '; ServerRenderer = 0', '',
    '; How far tiles are baked.', ';   -1 = the whole map', ';   0 to 128 = that many tiles', '; BakedRadius = -1', '',
    '[Extras]', '',
    '; Turns the bug fixes on.', '; EnableBugfixes = 1', '',
    '; Fixes a thing; needs EnableBugfixes = 1.', '; FixThing = 1', '',
    '[Logs]', '',
    '; The prefix of the log lines.', '; LogPrefix = "vp64"', '']) + '\r\n'
OPTION_SET = '# fixture\r\nRenderer\tBakedRadius\t4\r\n'
# (vpfix path, before ('-' = added), ui copy, last field, own id for the record)
VPFIX_ROWS = [
    ('(2) Vox Populi\\LUA\\LoadScreen.xml', 'c' * 64, '-', '13841', None),
    ('(3a) VP - EUI Compatibility Files\\LUA\\CityView.lua', 'd' * 64, 'CityView.lua', 'own',
     'highlight-bonuses-cityview'),
    ('VPUI\\FrontEnd\\LoadMenu.lua', '-', '-', '13827', None),
    ('UI_bc1\\Options\\OptionsMenu.lua', 'e' * 64, '-', 'own', 'highlight-bonuses-options'),
    ('VPUI Text\\VPUI_tips_en_us.xml', 'f' * 64, '-', '13840,13841', None),
]


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def put(root: Path, rel: str, data):
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(data.encode('utf-8') if isinstance(data, str) else data)
    return p


def tree_hashes(root: Path) -> dict:
    return {p.relative_to(root).as_posix(): sha(p.read_bytes()) for p in sorted(root.rglob('*')) if p.is_file()}


def record_payload(out: Path):
    rows = []
    root = out / 'payload'
    for v in sorted(p.name for p in root.iterdir()):
        for p in sorted((root / v).rglob('*'), key=lambda q: q.relative_to(root / v).as_posix()):
            if p.is_file():
                rows.append({'variant': v, 'path': str(p.relative_to(root / v)).replace('/', '\\'),
                             'sha256': sha(p.read_bytes()), 'size': p.stat().st_size})
    return rows


def make_out(base: Path, vpfix_rows=VPFIX_ROWS, test_build=True) -> Path:
    out = base / 'out'
    for v in ('std', 'm43'):
        pv = f'payload/{v}'
        put(out, f'{pv}/CvGameCore_Expansion2.dll', f'proxy {v}\n')
        put(out, f'{pv}/vp64helper.exe', f'helper {v}\n')
        put(out, f'{pv}/vpproxy.ini', VPPROXY)
        put(out, f'{pv}/VP64/VP64Server.exe', f'server {v}\n')
        put(out, f'{pv}/VP64/release-options.txt', OPTION_SET)
        put(out, f'{pv}/VP64/manifest.json', json.dumps({'format': 1, 'x86_dlls': [{'sha256': X86[v].upper(),
                                                                                       'origin': 'fixture'}],
                                                          'option_offers': {'Renderer': {'BakedRadius': 8}}}))
        put(out, f'options/{v}/options-schema.tsv', SCHEMA)
        put(out, f'options/{v}/VP64Options.default.ini', DEFAULT_INI)
    lines = ['# vpfix.tsv (fixture)', 'release\tRelease-5.5.1', 'dll\t' + X86['std'], 'dll\t' + X86['m43']]
    files = []
    for rel, before, ui, last, own in vpfix_rows:
        body = f'fixed {rel}\r\n'.encode('utf-8')
        put(out, 'payload/vpfix/' + rel.replace('\\', '/'), body)
        lines.append('\t'.join(['file', rel, before, sha(body), ui, last]))
        mod, path = rel.split('\\', 1)
        files.append({'mod': mod, 'path': path.replace('\\', '/'), **({'own': own} if own else {})})
    put(out, 'payload/vpfix/vpfix.tsv', '\r\n'.join(lines) + '\r\n')
    exe = put(out, EXE, b'MZ fake installer 5721\n')
    put(out, 'SHA256SUMS.txt', f'{sha(exe.read_bytes())}  {EXE}\n')
    put(out, 'vp64-1234567.profdata', b'fake profile 5721\n')
    rec = {'format': 1, 'release': RELEASE, 'vp_version': VP,
           'vp_link': 'https://github.com/VoxPopuliTeam/Vox-Populi/releases/tag/Release-5.5.1', 'shell_config': 'i3',
           'test_build': test_build, 'min_vc_runtime': {'version': '14.43.34808'},
           'works': {v: {'tag': 'Release-5.5.1', 'x86_dlls': [X86[v]], 'tools_commit': 'not-a-commit',
                         'x64_commit': '1234567' + '0' * 33} for v in ('std', 'm43')},
           'payload': record_payload(out), 'source': None,
           'vp_fixes': {'release': 'Release-5.5.1', 'files': files},
           'exe': {'file': EXE, 'sha256': sha(exe.read_bytes()), 'size': exe.stat().st_size}}
    put(out, 'build-record.json', json.dumps(rec, indent=1) + '\n')
    return out


def run(out: Path, *extra, tools=True):
    argv = ['--out', str(out)] + (['--tools-tree', str(TOOLS_TREE)] if tools else []) + list(extra)
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = package.main(argv)
    return rc, buf.getvalue()


def rewrite_record(out: Path, change):
    p = out / 'build-record.json'
    rec = json.loads(p.read_text(encoding='utf-8'))
    change(rec)
    p.write_text(json.dumps(rec, indent=1) + '\n', encoding='utf-8')


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='pkg5721-'))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.out = make_out(self.tmp)

    def refused(self, needle, *extra, tools=True):
        before = tree_hashes(self.out)
        rc, txt = run(self.out, *extra, tools=tools)
        self.assertEqual(rc, 4, txt)
        self.assertIn('package: REFUSED:', txt)
        self.assertIn(needle, txt)
        self.assertEqual(tree_hashes(self.out), before, 'a refusal writes nothing')
        return txt


class Writes(Base):
    def test_outputs_and_two_runs_byte_equal(self):
        payload_before = tree_hashes(self.out / 'payload')
        exe_before = (self.out / EXE).read_bytes()
        rc, txt = run(self.out)
        self.assertEqual(rc, 0, txt)
        first = tree_hashes(self.out)
        rc, txt = run(self.out)
        self.assertEqual(rc, 0, txt)
        self.assertEqual(tree_hashes(self.out), first, 'a second run writes the same bytes')
        self.assertEqual(tree_hashes(self.out / 'payload'), payload_before, 'the payload is not touched')
        self.assertEqual((self.out / EXE).read_bytes(), exe_before)
        names = sorted(p.name for p in self.out.iterdir() if p.is_file())
        self.assertIn(package.MANIFEST, names)
        self.assertIn(f'VP64-Package-{RELEASE}-for-VP{VP}-std.zip', names)
        self.assertIn(f'VP64-Package-{RELEASE}-for-VP{VP}-m43.zip', names)
        self.assertFalse([n for n in names if n.endswith('.partial')])

    def test_json_form(self):
        self.assertEqual(run(self.out)[0], 0)
        raw = (self.out / package.MANIFEST).read_bytes()
        self.assertFalse(raw.startswith(b'\xef\xbb\xbf'))
        self.assertNotIn(b'\r', raw)
        doc = json.loads(raw.decode('utf-8'))
        self.assertEqual((json.dumps(doc, indent=2, sort_keys=True, ensure_ascii=False) + '\n').encode('utf-8'), raw)
        self.assertEqual(doc['format'], 1)
        self.assertEqual(doc['needs_reader'], 1)
        self.assertFalse(doc['options_live'])
        r = doc['release']
        self.assertEqual((r['label'], r['vp_release'], r['vp_version'], r['shell_config'], r['test_build']),
                         (RELEASE, 'Release-5.5.1', VP, 'i3', True))
        self.assertEqual(r['installer'], {'asset': EXE, 'sha256': sha(b'MZ fake installer 5721\n'),
                                          'size': len(b'MZ fake installer 5721\n')})
        self.assertEqual(doc['requires'], {'exe_builds': [{'steam_build': '1000002', 'time_date_stamp': 0x22222222,
                                                           'size_of_image': 0x03000000}],
                                           'min_vc_runtime': '14.43.34808'})
        self.assertEqual(doc['links']['releases'], 'https://github.com/VoxPopuliTeam/VP64/releases')

    def test_packages(self):
        self.assertEqual(run(self.out)[0], 0)
        doc = json.loads((self.out / package.MANIFEST).read_text(encoding='utf-8'))
        self.assertEqual([p['variant'] for p in doc['packages']], ['std', 'm43'])
        for pk in doc['packages']:
            v = pk['variant']
            zb = (self.out / pk['asset']).read_bytes()
            self.assertEqual((pk['sha256'], pk['size']), (sha(zb), len(zb)))
            self.assertEqual(pk['x86_dlls'], [X86[v]])
            self.assertEqual(pk['x86_dll_kept_as'], 'CvGameCore_Expansion2_x86.dll')
            self.assertEqual(pk['replaces'], 'CvGameCore_Expansion2.dll')
            self.assertEqual(pk['profdata'], {'asset': 'vp64-1234567.profdata', 'sha256': sha(b'fake profile 5721\n')})
            zips = [f['zip'] for f in pk['files']]
            self.assertEqual(zips, sorted(zips))
            self.assertEqual(len(pk['files']), 6)
            srv = next(f for f in pk['files'] if f['zip'] == 'payload/VP64/VP64Server.exe')
            self.assertEqual(srv, {'zip': 'payload/VP64/VP64Server.exe', 'root': 'cpdir', 'path': 'VP64\\VP64Server.exe',
                                   'sha256': sha(f'server {v}\n'.encode()), 'size': len(f'server {v}\n')})
            with zipfile.ZipFile(self.out / pk['asset']) as z:
                names = z.namelist()
                self.assertEqual(names, sorted(names))
                self.assertNotIn('vpfix/vpfix.tsv', names)
                self.assertNotIn(package.MANIFEST, names)
                self.assertEqual(sorted(n for n in names if n.startswith('vpfix/')),
                                 sorted(c['zip'] for c in doc['file_changes']))
                for zi in z.infolist():
                    self.assertEqual(zi.date_time, (1980, 1, 1, 0, 0, 0))
                    self.assertEqual(zi.extra, b'')
                    self.assertEqual(zi.compress_type, zipfile.ZIP_DEFLATED)
                for f in pk['files']:
                    self.assertEqual(sha(z.read(f['zip'])), f['sha256'])

    def test_file_changes(self):
        self.assertEqual(run(self.out)[0], 0)
        doc = json.loads((self.out / package.MANIFEST).read_text(encoding='utf-8'))
        got = {c['path']: c for c in doc['file_changes']}
        self.assertEqual({p: (c['root'], c['sha256_before'], c['modpack_ui_copy']) for p, c in got.items()}, {
            '(2) Vox Populi\\LUA\\LoadScreen.xml': ('mods', 'c' * 64, None),
            '(3a) VP - EUI Compatibility Files\\LUA\\CityView.lua': ('mods', 'd' * 64, 'CityView.lua'),
            'VPUI\\FrontEnd\\LoadMenu.lua': ('game_dlc', None, None),
            'UI_bc1\\Options\\OptionsMenu.lua': ('game_dlc', 'e' * 64, None),
            'VPUI_tips_en_us.xml': ('mygames_text', 'f' * 64, None)})
        self.assertEqual(got['(2) Vox Populi\\LUA\\LoadScreen.xml']['why'], '#13841')
        self.assertEqual(got['VPUI_tips_en_us.xml']['why'], '#13840, #13841')
        self.assertEqual(got['VPUI_tips_en_us.xml']['zip'], 'vpfix/VPUI Text/VPUI_tips_en_us.xml')
        self.assertTrue(got['UI_bc1\\Options\\OptionsMenu.lua']['why'].startswith('own: '))
        for c in got.values():
            self.assertEqual(c['sha256_after'], sha(f'fixed {c["zip"][len("vpfix/"):].replace("/", chr(92))}\r\n'.encode()))

    def test_options_and_switch(self):
        self.assertEqual(run(self.out)[0], 0)
        doc = json.loads((self.out / package.MANIFEST).read_text(encoding='utf-8'))
        o = {x['key']: x for x in doc['options']}
        self.assertEqual([x['key'] for x in doc['options']],
                         ['ServerRenderer', 'BakedRadius', 'EnableBugfixes', 'FixThing', 'LogPrefix'])
        b = o['BakedRadius']
        self.assertEqual((b['id'], b['kind'], b['default'], b['min'], b['max'], b['shipped'], b['offer']),
                         (1, 'int', -1, -1, 128, 4, 8))
        self.assertEqual(b['values'], [[-1, -1, '-1 = the whole map'], [0, 128, '0 to 128 = that many tiles']])
        self.assertEqual((o['EnableBugfixes']['main_switch'], o['FixThing']['parent'], o['FixThing']['kind']),
                         (True, 'EnableBugfixes', 'bool'))
        t = o['LogPrefix']
        self.assertEqual((t['id'], t['kind'], t['default'], t['shipped'], t['min']), ('t0', 'text', 'vp64', 'vp64', None))
        self.assertEqual(o['ServerRenderer']['shipped'], 0)
        self.assertNotIn('live', b)
        self.assertEqual(doc['switch']['config_ini'], {'section': 'DisableSystems',
                                                       'on': {'KeyOne': '1', 'KeyTwo': '1', 'KeyThree': '1'},
                                                       'former': ['OldKey', 'OlderKey'], 'stock_off': ['KeyOne']})
        self.assertEqual(doc['switch']['vpproxy_ini'], {'on': ['mode=on'], 'off': ['mode=off']})
        self.assertEqual(doc['switch']['vp64options_ini']['on'], {'ServerRenderer': 1})

    def test_sums(self):
        exe_line = (self.out / 'SHA256SUMS.txt').read_text(encoding='ascii').rstrip('\n')
        self.assertEqual(run(self.out)[0], 0)
        lines = (self.out / 'SHA256SUMS.txt').read_bytes().decode('ascii').split('\n')
        self.assertEqual(lines[-1], '')
        lines = lines[:-1]
        self.assertEqual(lines[0], exe_line)
        names = [ln.split('  ', 1)[1] for ln in lines[1:]]
        self.assertEqual(names, [package.MANIFEST, f'VP64-Package-{RELEASE}-for-VP{VP}-std.zip',
                                 f'VP64-Package-{RELEASE}-for-VP{VP}-m43.zip'])
        for ln in lines[1:]:
            h, n = ln.split('  ', 1)
            self.assertEqual(h, sha((self.out / n).read_bytes()))

    def test_sums_keeps_other_lines(self):
        p = self.out / 'SHA256SUMS.txt'
        p.write_bytes(p.read_bytes() + f'{"9" * 64}  vp64-1234567.profdata\n'.encode())
        self.assertEqual(run(self.out)[0], 0)
        lines = p.read_text(encoding='ascii').splitlines()
        self.assertEqual(len(lines), 5)
        self.assertTrue(lines[1].endswith('  vp64-1234567.profdata'))

    def test_label(self):
        rc, txt = run(self.out, '--label', '0.9b1h1')
        self.assertEqual(rc, 0, txt)
        self.assertTrue((self.out / f'VP64-Package-0.9b1h1-for-VP{VP}-std.zip').is_file())

    def test_test_build_without_the_commit_reads_the_working_tree(self):
        rc, txt = run(self.out, tools=False)
        self.assertEqual(rc, 0, txt)
        self.assertIn('package: LOUD:', txt)
        self.assertIn('tools files from working tree', txt)


class Refusals(Base):
    def test_usage(self):
        buf = io.StringIO()
        with contextlib.redirect_stderr(buf):
            self.assertEqual(package.main([]), 2)

    def test_missing_schema(self):
        (self.out / 'options' / 'm43' / 'options-schema.tsv').unlink()
        self.refused('options file is missing')

    def test_schemas_of_the_variants_differ(self):
        put(self.out, 'options/m43/options-schema.tsv', SCHEMA.replace('Bug fixes', 'Bug fixes 43'))
        self.refused('options schema or default file differs')

    def test_option_sets_differ(self):
        put(self.out, 'payload/m43/VP64/release-options.txt', '# fixture\r\nRenderer\tBakedRadius\t5\r\n')
        rewrite_record(self.out, lambda r: r.__setitem__('payload', record_payload(self.out)))
        self.refused('ships other option values')

    def test_payload_file_not_in_the_record(self):
        put(self.out, 'payload/std/VP64/stray.dll', b'stray')
        self.refused('is not in the record')

    def test_record_file_not_in_the_payload(self):
        (self.out / 'payload' / 'std' / 'vp64helper.exe').unlink()
        self.refused('which is not in')

    def test_vpfix_row_of_an_unknown_root(self):
        shutil.rmtree(self.tmp / 'out')
        make_out(self.tmp, vpfix_rows=VPFIX_ROWS + [('Some Folder\\x.lua', 'c' * 64, '-', '13841', None)])
        self.refused('lies under no root')

    def test_vpfix_row_installiss_leaves(self):
        shutil.rmtree(self.tmp / 'out')
        make_out(self.tmp, vpfix_rows=VPFIX_ROWS + [('VPUI\\Other\\y.lua', 'c' * 64, '-', '13841', None)])
        self.refused('lies under no root')

    def test_vpfix_added_row_elsewhere(self):
        shutil.rmtree(self.tmp / 'out')
        make_out(self.tmp, vpfix_rows=VPFIX_ROWS + [('(2) Vox Populi\\LUA\\New.lua', '-', '-', '13841', None)])
        self.refused('no SHA-256 before')

    def test_bad_hash_of_a_payload_file(self):
        put(self.out, 'payload/std/VP64/VP64Server.exe', b'another server\n')
        self.refused('the record says')

    def test_bad_hash_of_a_fixed_file(self):
        put(self.out, 'payload/vpfix/(2) Vox Populi/LUA/LoadScreen.xml', b'other\r\n')
        rewrite_record(self.out, lambda r: r.__setitem__('payload', record_payload(self.out)))
        self.refused('vpfix.tsv says')

    def test_bad_hash_of_the_exe(self):
        put(self.out, EXE, b'MZ another installer\n')
        self.refused('the record says')

    def test_sums_first_line_not_the_exe(self):
        put(self.out, 'SHA256SUMS.txt', f'{"0" * 64}  {EXE}\n')
        self.refused('first line')

    def test_stage_only_record(self):
        rewrite_record(self.out, lambda r: r.__setitem__('exe', None))
        self.refused('names no .exe')

    def test_x86_dlls_differ_from_the_record(self):
        rewrite_record(self.out, lambda r: r['works']['m43'].__setitem__('x86_dlls', ['0' * 64]))
        self.refused('x86_dlls')

    def test_release_without_the_tools_commit(self):
        rewrite_record(self.out, lambda r: r.__setitem__('test_build', False))
        self.refused('read at the build\'s tools commit', tools=False)

    def test_bad_label(self):
        self.refused('the label', '--label', 'a b')


class Hook(unittest.TestCase):
    """build_installer.py (c): the hook runs after the .exe, SHA256SUMS.txt and the record are written, and a refusal
    of the package is the build's refusal (exit 4). The run on a real build is 5724's desk entry."""

    def test_hook_order_and_refusal(self):
        src = (HERE.parent.parent / 'installer' / 'build_installer.py').read_text(encoding='utf-8')
        sums = src.index("(out / 'SHA256SUMS.txt').write_text(")
        rec = src.index("(out / 'build-record.json').write_text(", sums)
        hook = src.index('pkg.write_package(out)')
        self.assertLess(sums, rec)
        self.assertLess(rec, hook)
        self.assertIn("raise Refused(f'the package manifest (tools/release/package.py): {e}')", src[hook:hook + 400])
        self.assertLess(src.index('if a.stage_only:'), sums)   # after the --stage-only return: only a compiled build


if __name__ == '__main__':
    unittest.main()
