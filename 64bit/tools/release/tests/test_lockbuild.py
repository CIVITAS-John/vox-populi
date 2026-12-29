"""Ticket 5838: deps/dll.lock's build lines (`tools`, `epoch`, `verified`, `release`) describe a build of the lock's pin
(tools/release/lockbuild.py). Offline, under a second:

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_lockbuild.py

test_the_repository_lock fails on a lock whose re-pin left the four lines behind (main before 5838: they named
a2627c8ac of 2026-11-25 while `commit` was e90b3913f). Own code (GPL-3.0-or-later), impl-5838, 2026-12-19."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import lockbuild as L  # noqa: E402  tools/release/lockbuild.py

PIN = 'e90b3913fd6e4bd83014187f71cf03d179b91192'
SHA = 'AB' * 32


def lock(commit=PIN, folder='x64-e90b3913-pd29d6e6-pgo', tools='d29d6e606', verified='2026-12-19 21:30 EST, release-pgo '
         'of e90b3913f', epoch='SOURCE_DATE_EPOCH unset = the commit time of `tools`.', repin='2026-12-19', extra=''):
    return (f'# Re-pinned by ticket 5845, {repin}: x64 e90b3913f\n'
            f'repository  = https://example.invalid/fork.git\ncommit      = {commit}\n'
            f'# a comment\ntools       = c5-64bit-patch {tools} (main)\nepoch       = {epoch}\n'
            f'verified    = {verified}\n              second line\n'
            f'release     = <pins_dir>/dlls/{folder} (laid out by 5838): bin/CvGameCore_Expansion2.dll SHA-256\n'
            f'              {SHA} (1 B); bin/VP64Server.exe {SHA}\n{extra}')


def test_the_repository_lock():
    assert L.problems(L.LOCK.read_text(encoding='utf-8')) == []


def test_a_current_lock_passes():
    assert L.problems(lock()) == []
    assert L.problems(lock(folder='x64-e90b3913-pd29d6e6', epoch='SOURCE_DATE_EPOCH = 1766197800 (fixed)')) == []


def test_lines_left_behind_by_a_re_pin_fail():
    stale = lock(commit='f' * 40)
    got = '\n'.join(L.problems(stale))
    assert 'is not of the pin fffffffff' in got and '`verified` does not name the pin fffffffff' in got
    assert any('before the last re-pin' in p for p in L.problems(lock(repin='2026-12-20')))


def test_tools_and_folder_must_agree():
    assert any('was not built at `tools`' in p for p in L.problems(lock(tools='1234567aa')))
    assert any('names no c5-64bit-patch commit' in p for p in L.problems(lock(tools='HEAD')))


def test_each_key_once_and_the_forms():
    assert any('`epoch` starts 0 lines' in p for p in L.problems(lock().replace('epoch       =', '# epoch =')))
    assert any('`release` starts 2 lines' in p for p in L.problems(lock(extra='release = again\n')))
    assert any('`epoch` is neither' in p for p in L.problems(lock(epoch='whatever')))
    assert any('names no folder' in p for p in L.problems(lock(folder='../x64-e90b3913-pd29d6e6')))
    assert any('names no `bin/CvGameCore' in p for p in L.problems(lock().replace('bin/CvGameCore_Expansion2.dll', 'x.dll')))
    assert L.problems('commit = abc\n') == ['no 40-digit `commit` line']


def test_folder_check(tmp_path):
    d = tmp_path / 'dlls' / 'x64-e90b3913-pd29d6e6-pgo' / 'bin'
    d.mkdir(parents=True)
    text = lock()
    assert L.folder(text, str(tmp_path))[1] == {'bin/CvGameCore_Expansion2.dll': SHA, 'bin/VP64Server.exe': SHA}
    got = L.folder_problems(text, str(tmp_path))
    assert len(got) == 2 and all(p.endswith('missing') for p in got)
    (d / 'CvGameCore_Expansion2.dll').write_bytes(b'x')
    (d / 'VP64Server.exe').write_bytes(b'x')
    assert all('SHA-256 is not' in p for p in L.folder_problems(text, str(tmp_path)))
    import hashlib
    h = hashlib.sha256(b'x').hexdigest().upper()
    assert L.folder_problems(text.replace(SHA, h), str(tmp_path)) == []
    assert L.folder_problems(text, None) == ['`release` names no folder, or the pins_dir setting is not set']
    assert 'not laid out' in L.folder_problems(text, str(tmp_path / 'nothing'))[0]
