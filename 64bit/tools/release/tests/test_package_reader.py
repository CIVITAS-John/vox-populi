"""Hermetic tests of tools/release/package_reader.py (ticket 5723, release-builds.md section 37).

The packages are built here by hand from section 37 and the synthetic files of data/package_reader/ (no game, Vox
Populi or EXE byte; never the generator of 5721). The fake trees live in pytest's tmp_path. The owner's folders are
faked: USERPROFILE, ProgramFiles and the registry reader point into tmp_path, so the real Documents and Steam folders
are never read. The helper is never run: run_helper is replaced by a fake that records its arguments and the SHA-256
of the executable it was asked to run.

    set PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
    python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_package_reader.py
"""
import copy
import hashlib
import io
import json
import os
import re
import sys
import zipfile
from pathlib import Path
from types import SimpleNamespace

import pytest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import package_reader as pr  # noqa: E402

DATA = HERE / 'data' / 'package_reader'
LABEL = '0.1t5723'
VARIANTS = ('std', 'm43')


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def fx(rel: str) -> bytes:
    return DATA.joinpath(*rel.split('/')).read_bytes()


def fill_text(b: bytes) -> bytes:
    return re.sub(rb'@sha256:([^"]+)', lambda m: sha(fx(m.group(1).decode())).encode(), b)


def entries_of(variant: str) -> dict:
    """{zip name: bytes} of a package zip (37.3): payload/<the variant's payload>, vpfix/<the fixed files>."""
    out = {}
    base = DATA / 'payload' / variant
    for p in sorted(base.rglob('*')):
        if p.is_file():
            rel = p.relative_to(base).as_posix()
            b = p.read_bytes()
            if rel == 'VP64/manifest.template.json':
                rel, b = 'VP64/manifest.json', fill_text(b)
            out['payload/' + rel] = b
    for p in sorted((DATA / 'vpfix').rglob('*')):
        if p.is_file():
            out['vpfix/' + p.relative_to(DATA / 'vpfix').as_posix()] = p.read_bytes()
    return out


def make_zip(entries: dict) -> bytes:
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as zf:
        for name in sorted(entries):
            zi = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zf.writestr(zi, entries[name], compresslevel=9)
    return buf.getvalue()


def fill(node, rep):
    if isinstance(node, dict):
        return {k: fill(v, rep) for k, v in node.items()}
    if isinstance(node, list):
        return [fill(v, rep) for v in node]
    if isinstance(node, str) and node.startswith('@'):
        kind, _, arg = node[1:].partition(':')
        if kind == 'sha256':
            return sha(fx(arg))
        return rep[(kind, arg)]
    return node


class Pkg(SimpleNamespace):
    def write(self):
        self.manifest.write_bytes((json.dumps(self.json, indent=2, sort_keys=True, ensure_ascii=False) + '\n')
                                  .encode('utf-8'))

    def package(self, variant):
        return next(p for p in self.json['packages'] if p['variant'] == variant)

    def tamper(self, variant, name, data):
        """The zip rebuilt with one entry changed (or added, or removed when data is None); the json's zip size and
        SHA-256 follow it, its files list does not."""
        e = dict(self.entries[variant])
        if data is None:
            e.pop(name)
        else:
            e[name] = data
        zb = make_zip(e)
        self.zips[variant].write_bytes(zb)
        self.package(variant).update(sha256=sha(zb), size=len(zb))
        self.write()


def build(tmp: Path, mutate=None, entries_mutate=None) -> Pkg:
    d = tmp / 'release'
    d.mkdir(exist_ok=True)
    rep, zips, ents = {}, {}, {}
    for v in VARIANTS:
        e = entries_of(v)
        if entries_mutate:
            entries_mutate(v, e)
        zb = make_zip(e)
        z = d / f'VP64-Package-{LABEL}-for-VP5.5.1-{v}.zip'
        z.write_bytes(zb)
        zips[v], ents[v] = z, e
        rep[('files', v)] = [{'path': n[len('payload/'):].replace('/', '\\'), 'root': 'cpdir', 'sha256': sha(b),
                              'size': len(b), 'zip': n} for n, b in sorted(e.items()) if n.startswith('payload/')]
        rep[('zipsha256', v)] = sha(zb)
        rep[('zipsize', v)] = len(zb)
    j = fill(json.loads((DATA / 'package.template.json').read_text(encoding='utf-8')), rep)
    if mutate:
        mutate(j)
    pkg = Pkg(manifest=d / 'vp64-package.json', zips=zips, entries=ents, json=j)
    pkg.write()
    return pkg


def put(p: Path, b: bytes):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(b)


def make_tree(root: Path, form: str, variant: str, mg: Path = None, game: Path = None) -> SimpleNamespace:
    """A fake install of Vox Populi: My Games with config.ini and Text, the game's Assets\\DLC, VP in MODS or in a
    modpack."""
    mg = mg or root / 'MyGames'
    game = game or root / 'Game'
    put(mg / 'config.ini', b'[DisableSystems]\r\nDisableNothing=0\r\n')
    put(mg / 'Text' / 'VPUI_tips_en_us.xml', fx('vp/VPUI Text/VPUI_tips_en_us.xml'))
    dlc = game / 'Assets' / 'DLC'
    put(dlc / 'UI_bc1' / 'GameSetup' / 'PopulateUniques.lua', fx('vp/UI_bc1/GameSetup/PopulateUniques.lua'))
    put(dlc / 'VPUI' / 'FrontEnd' / 'FrontEnd.xml', b'synthetic front end')
    if form == 'mods':
        mods = mg / 'MODS'
        ui = None
    else:
        pack = dlc / 'VP Pack'
        mods = pack / 'Mods'
        ui = pack / 'UI' / 'LoadScreen.xml'
        put(ui, fx('vp/(2) Vox Populi/LUA/LoadScreen.xml'))
    cp = mods / '(1) Community Patch'
    put(cp / 'CvGameCore_Expansion2.dll', fx(f'vp/{variant}/CvGameCore_Expansion2.dll'))
    put(mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml', fx('vp/(2) Vox Populi/LUA/LoadScreen.xml'))
    return SimpleNamespace(root=root, mg=mg, game=game, cp=cp, mods=mods, ui=ui, form=form, variant=variant)


def args(pkg: Pkg, t, *extra, variant=None):
    v = variant or t.variant
    a = ['install', '--manifest', str(pkg.manifest), '--zip', str(pkg.zips[v]), '--variant', v, '--form', t.form,
         '--mygames', str(t.mg), '--game-dir', str(t.game)]
    if t.form == 'modpack':
        a += ['--cpdir', str(t.cp)]
    return a + list(extra)


def snap(root: Path) -> dict:
    return {p.relative_to(root).as_posix(): sha(p.read_bytes()) for p in root.rglob('*') if p.is_file()}


@pytest.fixture(autouse=True)
def env(tmp_path, monkeypatch):
    """The owner's folders faked into tmp_path; the helper's run replaced by a recorder."""
    reg = {}
    monkeypatch.setattr(pr, '_reg_value', lambda hive, key, name: reg.get((hive, key, name)))
    user = tmp_path / 'fakeuser'
    user.mkdir()
    monkeypatch.setenv('USERPROFILE', str(user))
    for v in ('OneDrive', 'OneDriveConsumer', 'OneDriveCommercial'):
        monkeypatch.delenv(v, raising=False)
    monkeypatch.setenv('ProgramFiles(x86)', str(tmp_path / 'fakepf86'))
    monkeypatch.setenv('ProgramFiles', str(tmp_path / 'fakepf'))
    e = SimpleNamespace(reg=reg, user=user, calls=[], on=None)

    def fake_helper(exe, a, cwd):
        e.calls.append({'exe': exe, 'args': list(a), 'cwd': cwd,
                        'exe_sha256': sha(Path(exe).read_bytes()) if os.path.isfile(exe) else None})
        if a[0] == 'on' and e.on:
            return e.on(a)
        return True, 0, f'{a[0]}: done (fake)'
    monkeypatch.setattr(pr, 'run_helper', fake_helper)
    return e


def run(capsys, a):
    rc = pr.main(a)
    return rc, capsys.readouterr().out


FIX_LINE = (b"# Vox Populi's own Lua fixes (pull requests 13841,13809) and the patch's own Lua changes: 4 of 4 files "
            b"replaced by the changed versions (1 of them added: Vox Populi has no such file)\r\n")


# ---------------------------------------------------------------------------------------------------------------
# installs

@pytest.mark.parametrize('form', ['mods', 'modpack'])
@pytest.mark.parametrize('variant', VARIANTS)
def test_install_both_forms_both_variants(tmp_path, capsys, env, form, variant):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', form, variant)
    rc, out = run(capsys, args(pkg, t, '--set', 'Renderer.BakedTileCameraRadius=8'))
    assert rc == 0, out
    assert f'RESULT: installed {LABEL} ({variant}, i3, {form} form) into {t.cp}' in out
    e = pkg.entries[variant]
    # VP's DLL kept, the package's DLL in its place
    assert (t.cp / 'CvGameCore_Expansion2_x86.dll').read_bytes() == fx(f'vp/{variant}/CvGameCore_Expansion2.dll')
    assert (t.cp / 'CvGameCore_Expansion2.dll').read_bytes() == e['payload/CvGameCore_Expansion2.dll']
    # every payload file; vpproxy.ini with install.iss's comment line about the fixes
    for name, b in e.items():
        if not name.startswith('payload/'):
            continue
        got = t.cp.joinpath(*name[len('payload/'):].split('/')).read_bytes()
        assert got == (b + FIX_LINE if name == 'payload/vpproxy.ini' else b), name
    # Vox Populi's files, by sha256_before (the modpack's UI copy with it)
    assert (t.mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml').read_bytes() == \
        fx('vpfix/(2) Vox Populi/LUA/LoadScreen.xml')
    if form == 'modpack':
        assert t.ui.read_bytes() == fx('vpfix/(2) Vox Populi/LUA/LoadScreen.xml')
    dlc = t.game / 'Assets' / 'DLC'
    assert (dlc / 'UI_bc1' / 'GameSetup' / 'PopulateUniques.lua').read_bytes() == \
        fx('vpfix/UI_bc1/GameSetup/PopulateUniques.lua')
    assert (dlc / 'VPUI' / 'FrontEnd' / 'LoadMenu.lua').read_bytes() == fx('vpfix/VPUI/FrontEnd/LoadMenu.lua')
    assert (t.mg / 'Text' / 'VPUI_tips_en_us.xml').read_bytes() == fx('vpfix/VPUI Text/VPUI_tips_en_us.xml')
    # the manifest laid beside the payload (37.3), byte for byte
    assert (t.cp / 'VP64' / 'vp64-package.json').read_bytes() == pkg.manifest.read_bytes()
    # VP64Options.ini: the release's set (i3) and the choice, by install.iss P64WriteOptions
    assert (t.mg / 'VP64Options.ini').read_bytes() == (
        f'; VP64Options.ini - options of the Vox Populi 64-bit patch, written by its installer ({LABEL}).\r\n'
        '; Every option is described in OPTIONS.md, shipped with the patch. Delete this file to get the full\r\n'
        '; file with every option at the next start (this also drops the settings the installer made).\r\n'
        '\r\n[Extras]\r\nHiddenEmbarks = 1\r\n\r\n[Renderer]\r\nBakedTileCameraRadius = 8\r\n').encode()
    # the package's own helper: on with all three files named, then terrain-cap
    helper_sha = sha(e['payload/vp64helper.exe'])
    assert [(c['exe'], c['args'], c['cwd'], c['exe_sha256']) for c in env.calls] == [
        (str(t.cp / 'vp64helper.exe'), ['on', '--config', str(t.mg / 'config.ini'), '--options',
                                         str(t.cp / 'vpproxy.ini'), '--vp64-options', str(t.mg / 'VP64Options.ini')],
         str(t.cp), helper_sha),
        (str(t.cp / 'vp64helper.exe'), ['terrain-cap', 'on', '--graphics', str(t.mg / 'GraphicsSettingsDX11.ini')],
         str(t.cp), helper_sha)]
    assert (t.mg / 'VP64').is_dir() and not (t.mg / 'VP64' / 'install').exists()
    assert not [p for p in tmp_path.rglob('*.p64tmp')]


def test_thin_text_choice_and_no_option_set(tmp_path, capsys, env):
    """thin: no `on`, terrain-cap only; a text option's 0 writes ""; a field and an option kind the reader does not
    know are ignored (the template carries both)."""
    def mut(j):
        j['release']['shell_config'] = 'thin'

    def ent(v, e):
        e.pop('payload/VP64/release-options.txt')
    pkg = build(tmp_path, mut, ent)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    rc, out = run(capsys, args(pkg, t, '--set', 'Interface.ChatPrefix=0', '--set', 'Extras.HiddenEmbarks=0'))
    assert rc == 0, out
    assert [c['args'][0] for c in env.calls] == ['terrain-cap']
    text = (t.mg / 'VP64Options.ini').read_bytes().decode()
    assert text.endswith('\r\n\r\n[Interface]\r\nChatPrefix = ""\r\n'), text   # HiddenEmbarks=0 is its default
    assert 'HiddenEmbarks' not in text


def test_text_choice_1_and_defaults_write_nothing(tmp_path, capsys, env):
    def mut(j):
        j['release']['shell_config'] = 'thin'

    def ent(v, e):
        e.pop('payload/VP64/release-options.txt')
    pkg = build(tmp_path, mut, ent)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    rc, out = run(capsys, args(pkg, t, '--set', 'Interface.ChatPrefix=1', '--set', 'Renderer.BakedTileCameraRadius=-1'))
    assert rc == 0, out
    assert not (t.mg / 'VP64Options.ini').exists()


def test_player_options_file_commented_default_line_replaced(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.mg / 'VP64Options.ini', b'[Extras]\n; help: HiddenEmbarks = 1).\n; HiddenEmbarks = 0\nOther = 2\n')
    rc, out = run(capsys, args(pkg, t))
    assert rc == 0, out
    assert (t.mg / 'VP64Options.ini').read_bytes() == \
        b'[Extras]\n; help: HiddenEmbarks = 1).\nHiddenEmbarks = 1\nOther = 2\n'   # LF kept, the default line set


# ---------------------------------------------------------------------------------------------------------------
# refusals: each with its exit code and output, nothing written

def assert_refused(capsys, tmp_path, a, code, *words):
    before = snap(tmp_path)
    rc, out = run(capsys, a)
    assert rc == code, out
    assert f'(exit {code})' in out, out
    for w in words:
        assert w in out, out
    assert snap(tmp_path) == before
    return out


def test_refuses_the_owners_my_games_by_fake_userprofile(tmp_path, capsys, env):
    pkg = build(tmp_path)
    mg = env.user / 'Documents' / 'My Games' / "Sid Meier's Civilization 5"
    t = make_tree(tmp_path / 'tree', 'mods', 'std', mg=mg)
    t.mg = Path(str(mg).upper())   # any letter case
    assert_refused(capsys, tmp_path, args(pkg, t), 6, '--mygames', 'the real My Games folder')
    assert env.calls == []


def test_refuses_the_owners_my_games_by_the_registry_documents(tmp_path, capsys, env):
    docs = tmp_path / 'movedDocs'
    env.reg[('HKCU', r'Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders', 'Personal')] = str(docs)
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'modpack', 'std', mg=docs / 'My Games' / "Sid Meier's Civilization 5")
    assert_refused(capsys, tmp_path, args(pkg, t), 6, 'the real My Games folder')


def test_refuses_a_steam_library_from_the_registry_and_libraryfolders_vdf(tmp_path, capsys, env):
    steam = tmp_path / 'fakesteam'
    lib2 = tmp_path / 'fakelib2'
    env.reg[('HKCU', r'Software\Valve\Steam', 'SteamPath')] = str(steam).replace('\\', '/')
    esc = str(lib2).replace('\\', '\\\\')
    put(steam / 'steamapps' / 'libraryfolders.vdf',
        ('"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"' + str(steam).replace('\\', '\\\\') + '"\n\t}\n'
         '\t"1"\n\t{\n\t\t"path"\t\t"' + esc + '"\n\t\t"label"\t\t""\n\t}\n}\n').encode())
    pkg = build(tmp_path)
    for game in (lib2 / 'steamapps' / 'common' / "Sid Meier's Civilization V",
                 steam / 'steamapps' / 'common' / "Sid Meier's Civilization V"):
        t = make_tree(tmp_path / 'tree', 'mods', 'std', game=game)
        assert_refused(capsys, tmp_path, args(pkg, t), 6, '--game-dir', "Steam library's steamapps\\common")


def test_refuses_a_steam_library_in_program_files(tmp_path, capsys, env):
    pkg = build(tmp_path)
    game = tmp_path / 'fakepf86' / 'Steam' / 'steamapps' / 'common' / "Sid Meier's Civilization V"
    t = make_tree(tmp_path / 'tree', 'modpack', 'm43', game=game)
    assert_refused(capsys, tmp_path, args(pkg, t), 6, "Steam library's steamapps\\common")


def test_refuses_a_vp_dll_the_package_is_not_for(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.cp / 'CvGameCore_Expansion2.dll', b'another Vox Populi DLL')
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'is not one the package std was made for', sha(b'another Vox Populi DLL'))


def test_refuses_the_other_variants_dll(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'm43')
    assert_refused(capsys, tmp_path, args(pkg, t, variant='std'), 5, 'is not one the package std was made for')


def test_refuses_a_bad_zip_hash(tmp_path, capsys, env):
    pkg = build(tmp_path)
    pkg.package('std')['sha256'] = 'ab' * 32
    pkg.write()
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'ab' * 32, sha(pkg.zips['std'].read_bytes()))


def test_refuses_a_zip_entry_of_another_hash(tmp_path, capsys, env):
    pkg = build(tmp_path)
    pkg.tamper('std', 'payload/VP64/VP64Server.exe', b'not the server the json names')
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'entry payload/VP64/VP64Server.exe has SHA-256 ' +
                   sha(b'not the server the json names'))


def test_refuses_a_zip_entry_the_json_does_not_name_and_a_missing_one(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    pkg.tamper('std', 'payload/extra.dll', b'extra')
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'entry payload/extra.dll is not named by the json')
    pkg.tamper('std', 'vpfix/VPUI/FrontEnd/LoadMenu.lua', None)
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'no entry vpfix/VPUI/FrontEnd/LoadMenu.lua')


@pytest.mark.parametrize('nr', [2, 9])
def test_refuses_a_higher_needs_reader_with_the_update_text(tmp_path, capsys, env, nr):
    pkg = build(tmp_path, lambda j: j.update(needs_reader=nr))
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 3, f'needs_reader {nr}', pr.UPDATE_TEXT)


@pytest.mark.parametrize('fmt', [2, 0, '1', None])
def test_refuses_another_format(tmp_path, capsys, env, fmt):
    pkg = build(tmp_path, lambda j: j.update(format=fmt))
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 3, 'format')


@pytest.mark.parametrize('bad', ['..\\evil.dll', 'VP64\\..\\..\\evil.dll', 'C:\\evil.dll', '\\evil.dll',
                                 'VP64\\CON.txt', 'VP64\\a|b.dll', 'VP64\\trailing.', 'VP64/slash.dll'])
def test_refuses_an_invalid_payload_path(tmp_path, capsys, env, bad):
    def mut(j):
        j['packages'][0]['files'].append({'path': bad, 'root': 'cpdir', 'sha256': '0' * 64, 'size': 0,
                                          'zip': 'payload/' + bad.replace('\\', '/')})
    pkg = build(tmp_path, mut)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 3, 'is not valid')


def test_refuses_an_invalid_file_changes_path(tmp_path, capsys, env):
    def mut(j):
        j['file_changes'][0]['path'] = '..\\(2) Vox Populi\\LUA\\LoadScreen.xml'
    pkg = build(tmp_path, mut)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 3, 'is not valid')


def test_refuses_a_null_before_on_a_file_other_than_loadmenu(tmp_path, capsys, env):
    pkg = build(tmp_path, lambda j: j['file_changes'][1].update(sha256_before=None))
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t), 3, 'a line not understood')


def test_refuses_an_installed_patch_and_a_record(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.cp / 'CvGameCore_Expansion2_x86.dll', b'x')
    put(t.cp / 'vpproxy.ini', b'mode=on\r\n')
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'already installed')
    (t.cp / 'CvGameCore_Expansion2_x86.dll').unlink()
    (t.cp / 'vpproxy.ini').unlink()
    put(t.mg / 'VP64' / 'install' / 'record.txt', b'VP64-INSTALL-RECORD\t1\r\n')
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'an install record is already in')


def test_refuses_a_config_ini_the_helper_cannot_take(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.mg / 'config.ini', b'[Other]\r\n')
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'no [DisableSystems] section')
    (t.mg / 'config.ini').unlink()
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'no config.ini in')


def test_refuses_a_utf16_options_file(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.mg / 'VP64Options.ini', '[Extras]\r\n'.encode('utf-16'))
    assert_refused(capsys, tmp_path, args(pkg, t), 5, 'is not a plain text file')


@pytest.mark.parametrize('item, words', [
    ('Renderer.ServerRenderer=1', 'is set by `vp64helper on`'),
    ('Renderer.NoSuchKey=1', 'is not an option of this release'),
    ('Extras.BakedTileCameraRadius=1', 'is not an option of this release'),
    ('Renderer.BakedTileCameraRadius=129', 'is not a whole number from -1 to 128'),
    ('Renderer.BakedTileCameraRadius', 'is not Section.Key=value'),
])
def test_refuses_a_set_the_release_does_not_take(tmp_path, capsys, env, item, words):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t, '--set', item), 2, words)


def test_refuses_a_set_named_twice(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t, '--set', 'Extras.HiddenEmbarks=1', '--set', 'Extras.HiddenEmbarks=0'),
                   2, 'the choices name HiddenEmbarks twice')


@pytest.mark.parametrize('drop', ['--manifest', '--zip', '--variant', '--form', '--mygames', '--game-dir'])
def test_every_path_is_required(tmp_path, capsys, env, drop):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    a = args(pkg, t)
    i = a.index(drop)
    del a[i:i + 2]
    assert_refused(capsys, tmp_path, a, 2, drop)


def test_modpack_needs_cpdir_and_mods_takes_only_its_own(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'modpack', 'std')
    a = args(pkg, t)
    i = a.index('--cpdir')
    del a[i:i + 2]
    assert_refused(capsys, tmp_path, a, 2, '--cpdir is required in the modpack form')
    t2 = make_tree(tmp_path / 'tree2', 'mods', 'std')
    assert_refused(capsys, tmp_path, args(pkg, t2, '--cpdir', str(tmp_path / 'elsewhere')), 2,
                   'in the mods form the folder is')


def test_helper_refusal_undoes_everything(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'modpack', 'std')

    def on(a):   # a helper that changed config.ini and wrote a side file before refusing
        cfg = Path(a[a.index('--config') + 1])
        cfg.write_bytes(cfg.read_bytes() + b'VP64=1\r\n')
        (cfg.parent / 'vp64-config-side.ini').write_bytes(b'side')
        return True, 1, 'refused: a synthetic refusal'
    env.on = on
    before = snap(tmp_path)
    rc, out = run(capsys, args(pkg, t))
    assert rc == 7, out
    assert '`vp64helper on` refused with exit code 1: refused: a synthetic refusal' in out
    assert 'rollback complete' in out and 'RESULT: FAILED (exit 7)' in out
    assert snap(tmp_path) == before
    assert not (t.cp / 'VP64').exists() and not (t.mg / 'VP64').exists()


# ---------------------------------------------------------------------------------------------------------------
# Vox Populi's files: left and named

def test_a_vp_file_of_another_hash_is_left_and_named(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    other = b'<Context><!-- changed by another mod --></Context>\r\n'
    put(t.mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml', other)
    rc, out = run(capsys, args(pkg, t))
    assert rc == 0, out
    left = ("vpfix left (not Vox Populi's own file: changed by another mod or by hand): "
            f"(2) Vox Populi\\LUA\\LoadScreen.xml SHA-256 {sha(other)}")
    assert left in out
    assert (t.mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml').read_bytes() == other
    ini = (t.cp / 'vpproxy.ini').read_bytes().decode()
    assert '# ' + left + '\r\n' in ini
    assert ("3 of 4 files replaced by the changed versions (1 of them added: Vox Populi has no such file), 1 left as "
            "they are (changed by another mod or by hand: (2) Vox Populi\\LUA\\LoadScreen.xml)") in ini


def test_modpack_ui_copy_both_or_neither(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'modpack', 'm43')
    put(t.ui, b'another UI copy')
    rc, out = run(capsys, args(pkg, t))
    assert rc == 0, out
    assert f"the modpack's copy UI\\LoadScreen.xml is another file, SHA-256 {sha(b'another UI copy')}; both or " \
           "neither): (2) Vox Populi\\LUA\\LoadScreen.xml" in out
    assert (t.mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml').read_bytes() == fx('vp/(2) Vox Populi/LUA/LoadScreen.xml')
    assert t.ui.read_bytes() == b'another UI copy'


def test_already_fixed_and_loadmenu_of_another_hash(tmp_path, capsys, env):
    pkg = build(tmp_path)
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    put(t.mods / '(2) Vox Populi' / 'LUA' / 'LoadScreen.xml', fx('vpfix/(2) Vox Populi/LUA/LoadScreen.xml'))
    lm = t.game / 'Assets' / 'DLC' / 'VPUI' / 'FrontEnd' / 'LoadMenu.lua'
    put(lm, b'-- a newer Vox Populi has one')
    rc, out = run(capsys, args(pkg, t))
    assert rc == 0, out
    assert lm.read_bytes() == b'-- a newer Vox Populi has one'
    assert ("vpfix left (a file the installer did not put there: another mod's or a newer Vox Populi's): "
            f"VPUI\\FrontEnd\\LoadMenu.lua SHA-256 {sha(b'-- a newer Vox Populi has one')}") in out
    assert '2 of 4 files replaced by the changed versions, 1 already fixed, 1 left as they are' in out


def test_fixes_not_for_this_dll_change_no_vp_file(tmp_path, capsys, env):
    """PROPOSAL P1: file_changes_dlls names the VP DLLs the fixes are for; another DLL gets install.iss's note."""
    pkg = build(tmp_path, lambda j: j.update(file_changes_dlls=['cd' * 32]))
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    before = snap(t.mods / '(2) Vox Populi')
    rc, out = run(capsys, args(pkg, t))
    assert rc == 0, out
    assert snap(t.mods / '(2) Vox Populi') == before
    assert not (t.game / 'Assets' / 'DLC' / 'VPUI' / 'FrontEnd' / 'LoadMenu.lua').exists()
    vp = sha(fx('vp/std/CvGameCore_Expansion2.dll'))
    assert (t.cp / 'vpproxy.ini').read_bytes().endswith(
        f"# Vox Populi's own Lua fixes: not put in: this Vox Populi (DLL SHA-256 {vp}) is not one the fixes are "
        "for, no file of Vox Populi was changed\r\n".encode())


def test_payload_rules_of_install_iss(tmp_path, capsys, env):
    t = make_tree(tmp_path / 'tree', 'mods', 'std')
    pkg = build(tmp_path, entries_mutate=lambda v, e: e.pop('payload/shell_composite.ini'))
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'the i3 configuration needs shell_composite.dll')
    pkg = build(tmp_path, lambda j: j['release'].update(shell_config='i2'))
    assert_refused(capsys, tmp_path, args(pkg, t), 4, 'holds an option set')


def test_writes_never_follow_a_name_outside_the_named_folders(tmp_path):
    w = pr.Writer([str(tmp_path / 'a')], [])
    with pytest.raises(pr.Refused) as e:
        w.check(str(tmp_path / 'b' / 'x.txt'))
    assert e.value.code == 7 and 'not under a folder named on the command line' in e.value.text
