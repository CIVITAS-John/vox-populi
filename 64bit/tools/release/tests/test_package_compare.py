"""Hermetic tests of tools/release/package_compare.py (ticket 5723, release-builds.md 37.4).

Two copies of the same synthetic fake tree get the same package by package_reader.py (the helper's run faked, as in
test_package_reader.py), then are compared; the 37.4 exclusions, each kind of difference, and the usage errors.

    set PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
    python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_package_compare.py
"""
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
import package_compare as pc  # noqa: E402
import package_reader as pr  # noqa: E402
from test_package_reader import args, build, env, make_tree, put  # noqa: E402,F401  (env: the autouse fixture)


def two_installs(tmp_path, capsys, form='mods', variant='std'):
    pkg = build(tmp_path)
    trees = []
    for name in ('A', 'B'):
        t = make_tree(tmp_path / name, form, variant)
        assert pr.main(args(pkg, t, '--set', 'Renderer.BakedTileCameraRadius=8')) == 0
        trees.append(t)
    capsys.readouterr()
    return trees


def run(capsys, *a):
    rc = pc.main([str(x) for x in a])
    return rc, capsys.readouterr().out


@pytest.mark.parametrize('form', ['mods', 'modpack'])
@pytest.mark.parametrize('variant', ['std', 'm43'])
def test_two_installs_of_one_package_are_equal(tmp_path, capsys, form, variant):
    a, b = two_installs(tmp_path, capsys, form, variant)
    rc, out = run(capsys, a.root, b.root, '--exclude-default')
    assert rc == 0, out
    assert 'RESULT: EQUAL:' in out and '(0 excluded)' not in out   # the laid manifest is excluded on both sides
    for pat, _w, _t in pc.DEFAULT_EXCLUDES:
        assert pat in out


def test_the_31_4_list_is_left_out_exactly(tmp_path, capsys):
    a, b = two_installs(tmp_path, capsys)
    put(a.mg / 'VP64' / 'install' / 'record.txt', b'the installer\'s record')
    put(a.mg / 'VP64' / 'install' / 'backup' / ('0' * 64), b'a backup')
    put(a.mg / 'Logs' / 'VP64' / 'run' / 'x.txt', b'a log')
    put(b.root / 'setup.log', b'the installer\'s log')
    (b.cp / 'VP64' / 'vp64-package.json').unlink()   # the reader-only file (the .exe does not lay it)
    rc, out = run(capsys, a.root, b.root, '--exclude-default')
    assert rc == 0, out
    assert 'RESULT: EQUAL:' in out
    rc, out = run(capsys, a.root, b.root)
    assert rc == 1, out
    assert 'excluded: nothing' in out
    for rel in ('MyGames\\VP64\\install\\record.txt', 'MyGames\\Logs\\VP64\\run\\x.txt', 'setup.log',
                'MyGames\\MODS\\(1) Community Patch\\VP64\\vp64-package.json'):
        assert rel in out, out
    assert 'RESULT: DIFFERENT: 5 paths differ' in out


def test_only_a_near_name_is_not_excluded(tmp_path, capsys):
    a, b = two_installs(tmp_path, capsys)
    put(a.mg / 'VP64' / 'installer.txt', b'not the install folder')
    put(a.cp / 'VP64' / 'vp64-package.json.bak', b'not the laid manifest')
    put(a.mg / 'MyLogs' / 'x.txt', b'not a Logs folder')
    rc, out = run(capsys, a.root, b.root, '--exclude-default')
    assert rc == 1, out
    assert 'RESULT: DIFFERENT: 3 paths differ' in out


def test_every_difference_is_named(tmp_path, capsys):
    a, b = two_installs(tmp_path, capsys)
    put(a.cp / 'vpproxy.ini', b'mode=off\r\n')
    put(a.mg / 'only-a.txt', b'a')
    put(b.game / 'only-b.txt', b'b')
    rc, out = run(capsys, a.root, b.root, '--exclude-default')
    assert rc == 1, out
    assert 'differs: MyGames\\MODS\\(1) Community Patch\\vpproxy.ini A ' in out
    assert 'only in A: MyGames\\only-a.txt' in out
    assert 'only in B: Game\\only-b.txt' in out
    assert 'RESULT: DIFFERENT: 3 paths differ' in out


def test_letter_case_of_a_path_does_not_count(tmp_path, capsys):
    a, b = two_installs(tmp_path, capsys)
    f = b.mg / 'Text' / 'VPUI_tips_en_us.xml'
    data = f.read_bytes()
    f.unlink()
    put(b.mg / 'Text' / 'vpui_TIPS_en_us.xml', data)
    rc, out = run(capsys, a.root, b.root, '--exclude-default')
    assert rc == 0, out


def test_usage(tmp_path, capsys):
    (tmp_path / 'a').mkdir()
    rc, out = run(capsys, tmp_path / 'a', tmp_path / 'missing')
    assert rc == 2 and 'RESULT: USAGE (exit 2)' in out and 'missing is not a folder' in out
    rc, out = run(capsys, tmp_path / 'a')
    assert rc == 2 and 'RESULT: USAGE (exit 2)' in out
    rc, out = run(capsys, tmp_path / 'a', tmp_path / 'a', '--no-such-flag')
    assert rc == 2 and 'RESULT: USAGE (exit 2)' in out
