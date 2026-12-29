"""Exercise desktop packaging without a game installation or native toolchain."""

import json
import struct
import sys
from types import SimpleNamespace
import zipfile

import pytest

import build_vd as vd

# PE timestamp and image size, as in 64bit/tools/exebuild/builds.py.
DESKTOP_BUILD = (0x546CD0A8, 0x06519000)  # Steam 4390913
NEWER_BUILD = (0x6AF3837D, 0x063A2000)  # Steam 26577625


def write_dx11(path, stamp=DESKTOP_BUILD[0], size_of_image=DESKTOP_BUILD[1]):
    """Write just enough of a 32-bit PE header to identify a game build."""
    header = bytearray(0x200)
    header[:2] = b'MZ'
    struct.pack_into('<I', header, 0x3C, 0x80)
    header[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<I', header, 0x80 + 8, stamp)
    struct.pack_into('<H', header, 0x80 + 24, 0x10B)
    struct.pack_into('<I', header, 0x80 + 24 + 56, size_of_image)
    path.write_bytes(header)


@pytest.mark.parametrize('game', [DESKTOP_BUILD, NEWER_BUILD])
@pytest.mark.parametrize('flags', [[], ['--dll']])
def test_deploy_pairs_desktop_server_and_gamecore(tmp_path, monkeypatch, flags, game):
    """Both deployment commands must replace the stock server, even with a standalone build nearby."""
    cp = tmp_path / 'MODS' / vd.CP
    (cp / 'VP64').mkdir(parents=True)
    (cp / 'VP64/manifest.json').write_text('{}')
    (cp / vd.COMPOSITE).write_bytes(b'old compositor')
    (cp / 'shell_composite.sha256').write_bytes(b'old hashes')
    fallback = cp / 'CvGameCore_Expansion2_x86.dll'
    fallback.write_bytes(b'original')
    record = tmp_path / 'VP64/install/record.txt'
    record.parent.mkdir(parents=True)
    record.write_text(f'release\t{vd.VERSION}\n')
    write_dx11(tmp_path / 'CivilizationV_DX11.exe', *game)

    def installer(stage):
        """Supply the installer layout with a stock server and a renamed gamecore."""
        pack = stage / 'VP64'
        pack.mkdir()
        (stage / vd.DLL).write_bytes(b'proxy')
        (stage / vd.COMPOSITE).write_bytes(b'stock compositor')
        (pack / vd.SERVER).write_bytes(b'stock')
        (pack / 'manifest.json').write_text(json.dumps({
            'x86_dlls': [{'sha256': vd.sha(fallback)}], 'x64_dll': {'file': 'gamecore.dll'},
            'files': {vd.SERVER: vd.sha(pack / vd.SERVER)}, 'purity': {'file': 'purity.tsv'}, 'built': {},
        }))
        return stage

    def compile_target(cmd, **kwargs):
        """Model the two server builders with distinguishable bundles."""
        if vd.VP / 'shell/build.cmd' in cmd:
            env = kwargs['env']
            assert vd.Path(env['VD_DESKTOP_TABLES']).read_bytes() == b'stock'
            folder = vd.Path(env['C5_SHELL_BUILD']) / 'bin'
            folder.mkdir(parents=True)
            (folder / vd.COMPOSITE).write_bytes(b'new compositor')
        if vd.VP / 'server/build_server.py' in cmd:
            if '--standalone-only' not in cmd:
                stock = vd.Path(kwargs['env']['VD_DESKTOP_TABLES'])
                assert stock.read_bytes() == b'stock'
            folder = cmd[cmd.index('--out') + 1] / 'bin'
            folder.mkdir(parents=True)
            target = b'standalone' if '--standalone-only' in cmd else b'desktop'
            (folder / vd.SERVER).write_bytes(target)
            (folder / vd.DLL).write_bytes(target + b' DLL')

    monkeypatch.setattr(vd, 'OUT', tmp_path / 'out')
    monkeypatch.setattr(vd, 'install_dirs', lambda: (tmp_path, tmp_path))
    monkeypatch.setattr(vd, 'extract_live', installer)
    monkeypatch.setattr(vd.subprocess, 'run', compile_target)
    monkeypatch.setattr(sys, 'argv', ['build_vd.py', '--deploy', *flags])
    vd.main()
    pack = cp / 'VP64'
    manifest = json.loads((pack / 'manifest.json').read_text())
    import shell_manifest
    assert (cp / vd.COMPOSITE).read_bytes() == b'new compositor'
    assert not shell_manifest.check(cp)
    assert (pack / vd.SERVER).read_bytes() == b'desktop'
    assert (pack / 'gamecore.dll').read_bytes() == b'desktop DLL'
    assert manifest['files'][vd.SERVER] == vd.sha(pack / vd.SERVER)
    assert manifest['x64_dll']['sha256'] == vd.sha(pack / 'gamecore.dll')


@pytest.mark.parametrize('cache_hit', [False, True])
def test_bundle_ships_one_desktop_build(tmp_path, monkeypatch, cache_hit):
    """Exercise the release entry point with distinct stock and newly built files."""
    monkeypatch.syspath_prepend(str(vd.VP / 'tools/installer'))
    import build_installer as installer

    def stock(stage):
        """Supply only the verified build inputs and a stock file that must not ship."""
        live = stage / 'VP64'
        live.mkdir()
        (live / vd.SERVER).write_bytes(b'stock')
        (stage / 'extra.dll').write_bytes(b'unexpected')
        (live / 'manifest.json').write_text(json.dumps({
            'release': 'Release-5.5.1', 'x86_dlls': [{'sha256': vd.sha(vd.SRC / vd.CP / vd.DLL), 'origin': 'VP'}],
            'options': {'Renderer': {'ServerUnits': 1}},
        }))
        return stage

    def image(path, machine):
        """Write a recognizable PE stub with the machine field checked by the packer."""
        path.parent.mkdir(parents=True, exist_ok=True)
        write_dx11(path)
        with path.open('r+b') as stream:
            stream.seek(0x84)
            stream.write(struct.pack('<H', machine) + path.name.encode())

    libraries = ['CvLocalization_x64.dll', 'CvGameDatabase_x64.dll', 'lua51_x64.dll']

    def compile_target(cmd, **kwargs):
        """Provide only the outputs enabled by the build command."""
        if vd.VP / 'server/build_server.py' in cmd:
            desktop = cmd[cmd.index('--out') + 1]
            for name in [vd.DLL, vd.SERVER, *libraries]:
                image(desktop / 'bin' / name, 0x8664)
            if '--no-proxy' not in cmd and '--standalone-only' not in cmd:
                for name in [vd.DLL, 'vp64helper.exe']:
                    image(desktop / 'proxy/bin' / name, 0x14c)
        elif vd.VP / 'shell/build.cmd' in cmd:
            image(vd.Path(kwargs['env']['C5_SHELL_BUILD']) / 'bin' / vd.COMPOSITE, 0x14c)
        elif cmd[0] == 'git':
            # pack.py reads the in-game options screen from the bundled commit.
            answer = {'rev-parse': b'a' * 40, 'cat-file': b'screen\n', 'status': b''}[cmd[3]]
            return SimpleNamespace(returncode=0, stdout=answer)
        else:
            pytest.fail(f'Unexpected build command: {cmd}')

    desktop = tmp_path / 'release/desktop'
    monkeypatch.setenv('VD_X86_CACHE_HIT', 'true' if cache_hit else 'false')
    if cache_hit:
        for name in [vd.DLL, 'vp64helper.exe']:
            binary = desktop / 'proxy/bin' / name
            image(binary, 0x14c)
            with binary.open('ab') as stream:
                stream.write(b'cached')

    monkeypatch.setattr(vd, 'OUT', tmp_path)
    monkeypatch.setattr(vd, 'extract_live', stock)
    monkeypatch.setattr(vd.subprocess, 'check_output', lambda cmd, **kwargs: 'a' * 40 if 'rev-parse' in cmd else b'')
    monkeypatch.setattr(vd.subprocess, 'run', compile_target)
    monkeypatch.setattr(installer.notices, 'licence_texts', lambda deps: ('lua', 'zlib'))
    monkeypatch.setattr(installer.notices, 'helper_zlib_text', lambda deps: ('1.3.1', 'helper zlib'))
    monkeypatch.setattr(sys, 'argv', ['build_vd.py', '--release', '--server', '--bundle'])
    vd.main()

    patch = tmp_path / 'unpacked'
    with zipfile.ZipFile(desktop / 'bin' / vd.BUNDLE) as archive:
        archive.extractall(patch)
    live = patch / 'VP64'
    data = json.loads((live / 'manifest.json').read_text())
    assert data['built']['fork_commit'] == 'a' * 40
    assert data['shell_config'] == 'i3'
    options = installer.options_schema.parse_option_set((live / 'release-options.txt').read_text())
    assert options['renderer', 'serverunits'] == data['options']['Renderer']['ServerUnits'] == 1
    assert not installer.shell_manifest().check(patch)
    assert not (patch / 'extra.dll').exists()
    for name in [vd.DLL, 'vp64helper.exe']:
        assert vd.sha(patch / name) == vd.sha(desktop / 'proxy/bin' / name)
        assert (patch / name).read_bytes().endswith(b'cached') == cache_hit
    assert vd.sha(patch / vd.COMPOSITE) == vd.sha(desktop / 'bin' / vd.COMPOSITE)
    for name in [vd.SERVER, *libraries]:
        assert vd.sha(live / name) == data['files'][name] == vd.sha(desktop / 'bin' / name)
    for name in ['VP64OptionsMenu.lua', 'VP64OptionsMenu.xml']:
        assert vd.sha(live / name) == data['files'][name]
    core = data['x64_dll']
    assert vd.sha(live / core['file']) == core['sha256'] == vd.sha(desktop / 'bin' / vd.DLL)
    assert vd.sha(live / data['purity']['file']) == data['purity']['sha256']


def test_gamecore_carries_the_vox_populi_version(tmp_path):
    """Recordings need the Vox Populi version, which VD's build names do not contain."""
    sys.path.insert(0, str(vd.VP / 'tools/x64-dll'))
    import build

    def generated(source):
        """Return the version file generated for a source tree."""
        info = {'describe': 'vd-x64-1234567-0-g1234567', 'mode': 'git', 'dirty': False, 'src': source}
        build.write_commit_overlay(tmp_path / 'out', info)
        return (tmp_path / 'out/gen/commit_id.inc').read_text(encoding='utf-8')

    script = tmp_path / 'VPSetupData.iss'
    # The same output folder must follow each new release, including one named with two numbers.
    for named, recorded in [('5.5.1', '5.5.1'), ('5.6', '5.6.0')]:
        script.write_text(f'#define MyAppName "Vox Populi"\n#define MyAppVersion "{named}"\n')
        text = generated(tmp_path)
        assert 'vd-x64-1234567-0-g1234567 Clean' in text
        assert f'#define VOX_POPULI_VERSION "{recorded}"\n' in text

    # A changed installer script must stop the build, or recordings would lose the version again.
    script.write_text('#define MyAppVersion GetVersion()\n')
    with pytest.raises(build.SrcError):
        generated(tmp_path)

    # VD's own installer script must have a version the build can read.
    recorded = build.vox_populi_version(vd.SRC)
    assert recorded
    assert f'#define VOX_POPULI_VERSION "{recorded}"\n' in generated(vd.SRC)
