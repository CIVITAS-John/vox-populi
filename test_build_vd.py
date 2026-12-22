"""Exercise desktop packaging without a game installation or native toolchain."""

import json
import sys

import pytest

import build_vd as vd


@pytest.mark.parametrize('flags', [[], ['--dll']])
def test_deploy_pairs_desktop_server_and_gamecore(tmp_path, monkeypatch, flags):
    """Both deployment commands must replace the stock server, even with a standalone build nearby."""
    cp = tmp_path / 'MODS' / vd.CP
    (cp / 'VP64').mkdir(parents=True)
    (cp / 'VP64/manifest.json').write_text('{}')
    fallback = cp / 'CvGameCore_Expansion2_x86.dll'
    fallback.write_bytes(b'original')
    record = tmp_path / 'VP64/install/record.txt'
    record.parent.mkdir(parents=True)
    record.write_text(f'release\t{vd.VERSION}\n')
    (tmp_path / 'CivilizationV_DX11.exe').touch()

    def installer(stage):
        """Supply the installer layout with a stock server and a renamed gamecore."""
        pack = stage / 'VP64'
        pack.mkdir()
        (pack / vd.SERVER).write_bytes(b'stock')
        (pack / 'manifest.json').write_text(json.dumps({
            'x86_dlls': [{'sha256': vd.sha(fallback)}], 'x64_dll': {'file': 'gamecore.dll'},
            'files': {vd.SERVER: vd.sha(pack / vd.SERVER)}, 'purity': {'file': 'purity.tsv'}, 'built': {},
        }))
        return stage

    def compile_target(cmd, **kwargs):
        """Model the two server builders with distinguishable bundles."""
        if vd.VP / 'server/build_server.py' in cmd:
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
    assert (pack / vd.SERVER).read_bytes() == b'desktop'
    assert (pack / 'gamecore.dll').read_bytes() == b'desktop DLL'
    assert manifest['files'][vd.SERVER] == vd.sha(pack / vd.SERVER)
    assert manifest['x64_dll']['sha256'] == vd.sha(pack / 'gamecore.dll')
