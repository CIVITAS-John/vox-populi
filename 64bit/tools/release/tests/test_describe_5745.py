"""Ticket 5745 (D429): the candidate locks' `describe` line is read from Release-* tags only.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/release/tests/test_describe_5745.py -q -p no:cacheprovider

A build from a plain copy puts that line into the DLL as its version string. The lock stage's own run() on a scratch
git repository with a small stand-in for the take's context; no gate, lock, build or game is touched.
"""
import os
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

import pytest

REL = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REL))

from stages import lock  # noqa: E402


class Ctx:
    """What stages/lock.py run() uses of take_release.py's context."""
    tag = 'Release-9.9'

    def __init__(self, fork: Path, work: Path, x64: str, i0: str, tag_commit: str):
        self.fork, self.work = fork, work
        self.out = {'branches': {'x64_commit': x64, 'i0_commit': i0}, 'survey': {'tag_commit': tag_commit}}

    def outputs(self, stage):
        return self.out[stage]

    def git(self, *args, check=True):
        cp = subprocess.run(['git', '-C', str(self.fork), '-c', 'user.name=t', '-c', 'user.email=t@example.invalid',
                             *args], capture_output=True, text=True)
        assert cp.returncode == 0 or not check, cp.stderr
        return cp.stdout.strip() if cp.returncode == 0 else ''

    def tool(self, name):
        return [name]

    def run(self, cmd, name='', heavy=True):
        return SimpleNamespace(rc=0, text='fingerprint = v1 ' + 'a' * 64 + ' 1 files\n', log='')

    def dir(self, name):
        d = self.work / name
        d.mkdir(parents=True, exist_ok=True)
        return d


@pytest.fixture
def ctx(tmp_path, monkeypatch):
    for k in [k for k in os.environ if k.startswith('GIT_')]:
        monkeypatch.delenv(k)
    monkeypatch.setenv('GIT_CONFIG_GLOBAL', os.devnull)
    monkeypatch.setenv('GIT_CONFIG_NOSYSTEM', '1')
    monkeypatch.setattr(lock, 'repository', lambda: 'https://example.invalid/fork.git')
    monkeypatch.setattr(lock._common, 'pins', lambda c: {'fingerprint': '', 'x64_commit': '', 'i0_commit': ''})
    fork = tmp_path / 'fork'
    fork.mkdir()
    c = Ctx(fork, tmp_path / 'work', '', '', '')
    c.git('init', '-q')
    c.git('commit', '-q', '--allow-empty', '-m', 'release')
    c.out['survey']['tag_commit'] = c.git('rev-parse', 'HEAD')
    return c


def describes(ctx) -> dict:
    """Run the stage on the branch heads in ctx.out; the describe line of each lock it wrote."""
    assert lock.run(ctx).status == 'ok'
    res = {}
    for kind in ('dll.lock', 'i0.lock'):
        text = (ctx.work / 'deps' / kind).read_text(encoding='utf-8')
        res[kind] = [ln.split('=', 1)[1].strip() for ln in text.splitlines() if ln.startswith('describe')]
    return res


def layered(ctx):
    """i0 = one commit on the release, tagged as a layer; x64 = one more, tagged as the next layer."""
    for key, layer in (('i0_commit', 'fixes'), ('x64_commit', 'feature')):
        ctx.git('commit', '-q', '--allow-empty', '-m', layer)
        ctx.git('tag', '-a', '-m', layer, f'export/vp64-x/{layer}')
        ctx.out['branches'][key] = ctx.git('rev-parse', 'HEAD')
    return [ctx.git('rev-parse', '--short', ctx.out['branches'][k]) for k in ('x64_commit', 'i0_commit')]


@pytest.mark.parametrize('annotated', [False, True])
def test_layer_tags_do_not_reach_the_candidate_locks(ctx, annotated):
    ctx.git('tag', *(['-a', '-m', 'r'] if annotated else []), 'Release-9.9', ctx.out['survey']['tag_commit'])
    x64, i0 = layered(ctx)
    assert describes(ctx) == {'dll.lock': [f'Release-9.9-2-g{x64}'], 'i0.lock': [f'Release-9.9-1-g{i0}']}


def test_no_release_tag_is_no_tag(ctx):
    layered(ctx)
    br = ctx.out['branches']
    assert describes(ctx) == {'dll.lock': [f'No-Tag {br["x64_commit"][:9]}'],
                              'i0.lock': [f'No-Tag {br["i0_commit"][:9]}']}
