"""Today's launcher contract, pinned (ticket 5725, release-builds.md 37.1 and 37.2a).

The launcher (Alpakinator/civ5vp-installer, read at aac461238 by 5721, 37.2a) takes from a release: the asset
VP64-Patch-<label>[-std-only]-for-VP<x.y.z>.exe, that asset's line in SHA256SUMS.txt (looked up by name), the options
page's rows inside the .exe, and payload\\std and payload\\m43 inside it. The package (vp64-package.json and the zips)
must leave all four as they are. Each test pins one, on a synthetic build output (5721's fixture,
test_package_writer.make_out, then tools/release/package.py as build_installer.py runs it) and on the lines of the
build's own code that make it. options_schema.py and patch64.iss are read only. A failure here means a change that a
released launcher may not read: change the launcher contract on purpose (release-builds.md 37), never this test alone.

    set PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
    python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_launcher_contract.py
"""
import hashlib
import json
import re
import sys
import zipfile
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
INSTALLER = REPO / 'tools' / 'installer'
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(INSTALLER))
import options_schema  # noqa: E402  (read only)
import test_package_writer as tw  # noqa: E402  (5721's synthetic build output)

# the launcher's rules as 37.2a reads them (patch64.rs parse_asset_name, parse_sha256_sums; mod.rs the profile)
LAUNCHER_EXE = re.compile(r'^VP64-Patch-(?P<label>.+?)(?P<std_only>-std-only)?-for-VP(?P<vp>\d+\.\d+\.\d+)\.exe$')
LAUNCHER_PROFILE = re.compile(r'^vp64-[0-9a-f]{7,}\.profdata$')
EXE = f'VP64-Patch-{tw.RELEASE}-for-VP{tw.VP}.exe'


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def launcher_sums(text: str) -> dict:
    """{name: sha256} as the launcher reads SHA256SUMS.txt: '<sha256> <name>', a '*' before the name allowed, a line
    whose first field is not 64 hex digits dropped."""
    out = {}
    for ln in text.splitlines():
        parts = ln.split(None, 1)
        if len(parts) == 2 and re.fullmatch(r'[0-9a-fA-F]{64}', parts[0]):
            out[parts[1].strip().lstrip('*')] = parts[0].lower()
    return out


@pytest.fixture
def out(tmp_path):
    """A release build's --out folder (not a test build: the .exe without -TEST), after package.py."""
    o = tw.make_out(tmp_path, test_build=False)
    (o / tw.EXE).rename(o / EXE)
    b = (o / EXE).read_bytes()
    tw.rewrite_record(o, lambda r: r['exe'].update(file=EXE))
    (o / 'SHA256SUMS.txt').write_text(f'{sha(b)}  {EXE}\n', encoding='ascii', newline='\n')
    rc, txt = tw.run(o)
    assert rc == 0, txt
    return o


def source(rel: str) -> str:
    return (REPO / rel).read_text(encoding='utf-8')


def test_the_exe_asset_name(out):
    # the build makes the name so (tools/installer/build_installer.py)
    assert "base = f'VP64-Patch-{release}-for-VP{vp_version}' + ('-TEST' if a.test_build else '')" in \
        source('tools/installer/build_installer.py')
    m = LAUNCHER_EXE.match(EXE)
    assert m and m['label'] == tw.RELEASE and m['vp'] == tw.VP and not m['std_only']
    # in the build output the launcher takes the .exe and nothing of the package for an installer or a profile
    names = sorted(p.name for p in out.iterdir() if p.is_file())
    assert [n for n in names if LAUNCHER_EXE.match(n)] == [EXE]
    assert [n for n in names if LAUNCHER_PROFILE.match(n)] == ['vp64-1234567.profdata']
    package = ['vp64-package.json', f'VP64-Package-{tw.RELEASE}-for-VP{tw.VP}-std.zip',
               f'VP64-Package-{tw.RELEASE}-for-VP{tw.VP}-m43.zip']
    assert all(n in names for n in package)
    assert not any(n.startswith('VP64-Patch-') for n in package)
    # a test build's name is not one the launcher offers
    assert not LAUNCHER_EXE.match(f'VP64-Patch-{tw.RELEASE}-for-VP{tw.VP}-TEST.exe')


def test_the_sums_first_line_is_the_exe(out):
    assert "(out / 'SHA256SUMS.txt').write_text(f'{eh}  {exe.name}\\n', encoding='ascii', newline='\\n')" in \
        source('tools/installer/build_installer.py')
    raw = (out / 'SHA256SUMS.txt').read_bytes()
    lines = raw.decode('ascii').split('\n')
    assert lines[0] == f'{sha((out / EXE).read_bytes())}  {EXE}'
    assert b'\r' not in raw and lines[-1] == ''
    sums = launcher_sums(raw.decode('ascii'))
    assert sums[EXE] == sha((out / EXE).read_bytes())
    # the package's lines follow it in the same form, and the launcher reads past them
    assert [ln.split('  ', 1)[1] for ln in lines[1:-1]] == [
        'vp64-package.json', f'VP64-Package-{tw.RELEASE}-for-VP{tw.VP}-std.zip',
        f'VP64-Package-{tw.RELEASE}-for-VP{tw.VP}-m43.zip']


OPTS_ROWS = [
    "  Opts.Add('Renderer|ServerRenderer|0|0|1|B|1|1|-1|Server draws the terrain');",
    "  Help.Add('The server draws the terrain.');",
    "  Opts.Add('Renderer|BakedRadius|-1|-1|128|R|4|0|-1|Baked tile radius');",
    "  Help.Add('How far tiles are baked.'#13#10'  -1 = the whole map'#13#10'  0 to 128 = that many tiles');",
    "  Opts.Add('Extras|EnableBugfixes|1|0|1|B|1|0|-1|Bug fixes');",
    "  Help.Add('Turns the bug fixes on.');",
    "  Opts.Add('Extras|FixThing|1|0|1|B|1|0|2|Fix a thing');",
    "  Help.Add('Fixes a thing; needs EnableBugfixes = 1.');",
    "  Opts.Add('Logs|LogPrefix|1|0|1|T|1|0|-1|Log prefix|vp64');",
    "  Help.Add('The prefix of the log lines.');",
    "  Vals.Add('1|-1|-1|-1 = the whole map');",
    "  Vals.Add('1|0|128|0 to 128 = that many tiles|8');",
    "  Items.Add('S|Renderer');",
    "  Items.Add('O|1|0');",
    "  Items.Add('O|1|1');",
    "  Items.Add('S|Extras');",
    "  Items.Add('O|1|2');",
    "  Items.Add('O|2|3');",
    "  Items.Add('S|Logs');",
    "  Items.Add('O|1|4');",
]


def test_the_options_page_row_format():
    """options_schema.pascal's rows (section|key|default|min|max|kind|start|locked|parent|title[|text]; Vals
    index|lo|hi|caption[|offer]; Items S|section, O|level|index) for 5721's synthetic schema, i3, an offer."""
    page = options_schema.build_page(tw.SCHEMA, tw.DEFAULT_INI, options_schema.parse_option_set(tw.OPTION_SET), 'i3',
                                     {('renderer', 'bakedradius'): 8})
    lines = options_schema.pascal(page)
    assert lines[:2] == ['procedure P64OptData(Opts, Help, Vals, Items: TStringList);', 'begin']
    assert lines[2:-1] == OPTS_ROWS
    assert lines[-1] == 'end;'
    # the build puts them into the .exe as procedure P64OptData (payload.iss)
    assert 'optdata (one-off 9081): the lines of procedure P64OptData (options_schema.pascal).' in \
        source('tools/installer/build_installer.py')


def test_payload_std_and_m43(out):
    iss = source('tools/installer/patch64.iss')
    for v in ('std', 'm43'):
        assert f'Source: "{{#P64Payload}}\\{v}\\*"; DestDir: "{{tmp}}\\payload\\{v}"' in iss
    assert "Payload := ExpandConstant('{tmp}\\payload\\') + Variant;" in iss
    assert "VARIANTS = (('std', 22), ('m43', 43))" in source('tools/installer/build_installer.py')
    # the build output keeps payload\std and payload\m43; each zip holds its variant's payload under payload/
    assert sorted(p.name for p in (out / 'payload').iterdir()) == ['m43', 'std', 'vpfix']
    j = json.loads((out / 'vp64-package.json').read_text(encoding='utf-8'))
    assert [p['variant'] for p in j['packages']] == ['std', 'm43']
    for p in j['packages']:
        v = p['variant']
        with zipfile.ZipFile(out / p['asset']) as zf:
            payload = sorted(n[len('payload/'):] for n in zf.namelist() if n.startswith('payload/'))
        want = sorted(q.relative_to(out / 'payload' / v).as_posix() for q in (out / 'payload' / v).rglob('*')
                      if q.is_file())
        assert payload == want
