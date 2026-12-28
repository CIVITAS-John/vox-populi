"""Exercise desktop packaging without a game installation or native toolchain."""

import json
import struct
import sys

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
