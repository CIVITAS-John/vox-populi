"""Ticket 5745 (D429): the DLL's version string is read from release tags only (Release-* and Vox Deorum's vd-x64-*).

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/x64-dll/tests/test_version_describe.py -q -p no:cacheprovider

Offline, no build: each test makes a small git repository shaped like the DLL source, with a Release-* tag and later
tags of a layered branch (export/vp64-<version>/<layer>), and reads the string through build.py's two ways to it:
resolve_src with a lock and upstream_source_info without one.
"""
from __future__ import annotations

import importlib.util
import os
import subprocess
from pathlib import Path

import pytest

X64 = Path(__file__).resolve().parent.parent


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@pytest.fixture(scope='module')
def xb():
    return _load('x64build_describe_t', X64 / 'build.py')


class Repo:
    """A scratch repository; `tag` makes a light tag, or an annotated one with annotated=True."""

    def __init__(self, path: Path):
        self.path = path
        (path / 'CvGameCoreDLL_Expansion2').mkdir(parents=True)
        (path / 'build_vp_clang.py').write_text('# scratch\n', encoding='utf-8')
        self.source = path / 'CvGameCoreDLL_Expansion2' / 'a.cpp'
        self.git('init', '-q')
        self.commit()

    def git(self, *args) -> str:
        cp = subprocess.run(['git', '-C', str(self.path), '-c', 'user.name=t', '-c', 'user.email=t@example.invalid',
                             *args], capture_output=True, text=True)
        assert cp.returncode == 0, cp.stderr
        return cp.stdout.strip()

    def commit(self) -> str:
        with open(self.source, 'a', encoding='utf-8', newline='\n') as f:
            f.write('// line\n')
        self.git('add', '-A')
        self.git('commit', '-q', '-m', 'c')
        return self.head()

    def head(self) -> str:
        return self.git('rev-parse', 'HEAD')

    def short(self) -> str:
        return self.git('rev-parse', '--short', 'HEAD')

    def tag(self, name: str, annotated: bool = False):
        self.git('tag', *(['-a', '-m', name] if annotated else []), name)


@pytest.fixture
def repo(tmp_path, monkeypatch):
    """No GIT_* variable and no git configuration of the machine reaches the scratch repository."""
    for k in [k for k in os.environ if k.startswith('GIT_')]:
        monkeypatch.delenv(k)
    monkeypatch.setenv('GIT_CONFIG_GLOBAL', os.devnull)
    monkeypatch.setenv('GIT_CONFIG_NOSYSTEM', '1')
    return Repo(tmp_path / 'fork')


def strings(xb, repo: Repo, tmp_path: Path, commit: str = '') -> set:
    """The version string by each way to it: with a lock at `commit` (default HEAD), and without a lock."""
    lock = tmp_path / 'dll.lock'
    lock.write_text(f'commit   = {commit or repo.head()}\ndescribe = Release-0.0-0-g000000000\n', encoding='utf-8')
    return {xb.version_string(xb.resolve_src(repo.path, unlocked=True, lock_path=lock)),
            xb.version_string(xb.upstream_source_info(repo.path))}


@pytest.mark.parametrize('release_annotated', [False, True])
@pytest.mark.parametrize('layer_annotated', [False, True])
def test_layer_tags_do_not_name_the_dll(xb, repo, tmp_path, release_annotated, layer_annotated):
    repo.tag('Release-9.9', release_annotated)
    for layer in ('upstream', 'port', 'fixes', 'speed', 'feature'):      # the last one sits on HEAD itself
        repo.commit()
        repo.tag(f'export/vp64-x/{layer}', layer_annotated)
    assert strings(xb, repo, tmp_path) == {f'Release-9.9-5-g{repo.short()} Clean'}


def test_dirty_tree_on_a_layer_tag(xb, repo, tmp_path):
    repo.tag('Release-9.9')
    repo.commit()
    repo.tag('export/vp64-x/feature', annotated=True)
    repo.source.write_text('// edited\n', encoding='utf-8')
    assert strings(xb, repo, tmp_path) == {f'Release-9.9-1-g{repo.short()} Dirty'}


def test_commit_on_the_release_tag_keeps_the_long_form(xb, repo, tmp_path):
    """A light Release tag and an annotated layer tag on one commit: git alone prefers the annotated one."""
    repo.tag('Release-9.9')
    repo.tag('export/vp64-x/upstream', annotated=True)
    assert strings(xb, repo, tmp_path) == {f'Release-9.9-0-g{repo.short()} Clean'}


def test_nearest_release_tag_wins(xb, repo, tmp_path):
    repo.tag('Release-9.8')
    repo.commit()
    repo.tag('Release-9.9')
    repo.commit()
    assert strings(xb, repo, tmp_path) == {f'Release-9.9-1-g{repo.short()} Clean'}


@pytest.mark.parametrize('vd_annotated', [False, True])
def test_vox_deorum_tags_name_the_dll(xb, repo, tmp_path, vd_annotated):
    """Vox Deorum: its release tag names the DLL; build-* and export/ tags nearer to HEAD do not."""
    tag = f'vd-x64-{repo.head()}'
    repo.tag(tag, vd_annotated)
    repo.commit()
    repo.tag('build-20260326-192030-4ee9ad9', annotated=True)
    repo.tag('export/vp64-x/feature')
    want = f'{tag}-1-g{repo.short()} Clean'
    assert strings(xb, repo, tmp_path) == {want}
    # CvGlobals.cpp keeps the part between the first '-' and the last ' ' in char shortVersion[64].
    assert len(want[want.index('-') + 1:want.rindex(' ')]) < xb.VERSION_SHORT_MAX


def test_the_nearest_of_both_release_tags_wins(xb, repo, tmp_path):
    """With upstream's tags fetched too, the nearest release tag names the DLL, whichever kind it is."""
    repo.tag('Release-9.9')
    repo.commit()
    repo.tag('vd-x64-abc')
    repo.commit()
    assert strings(xb, repo, tmp_path) == {f'vd-x64-abc-1-g{repo.short()} Clean'}
    repo.tag('Release-10.0')
    assert strings(xb, repo, tmp_path) == {f'Release-10.0-0-g{repo.short()} Clean'}


def test_no_release_tag_is_no_tag(xb, repo, tmp_path):
    """Without a reachable release tag the string says so, with or without other tags."""
    want = {f'No-Tag {repo.head()[:9]} Clean'}
    assert strings(xb, repo, tmp_path) == want
    repo.tag('export/vp64-x/feature', annotated=True)
    assert strings(xb, repo, tmp_path) == want


def test_pin_on_a_layered_branch_gives_no_tag_warning_cause(xb, repo, tmp_path):
    """The build warns when the checkout's describe differs from the lock's; a layer tag alone must not cause that."""
    repo.tag('Release-9.9')
    head = repo.commit()
    lock = tmp_path / 'dll.lock'
    lock.write_text(f'commit   = {head}\ndescribe = Release-9.9-1-g{repo.short()}\n', encoding='utf-8')
    repo.tag('export/vp64-x/feature')
    info = xb.resolve_src(repo.path, lock_path=lock)
    assert (info['mode'], info['describe']) == ('git', info['lock_describe'])
