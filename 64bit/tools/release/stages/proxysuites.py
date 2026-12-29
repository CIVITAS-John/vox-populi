"""proxysuites (ticket 5797): the proxy's own test scripts that need the take's build and no game, run on it, their exit
codes read by the gate. Until 5797 nothing ran them: tools/suites/areas.json names them under proxy-tests with needs
`build`, which run_suites.py lists and never runs, so test_proxy_session.py could not build its fake server from ticket
5283 (2026-12-06) until 5792 (2026-12-18) and nobody saw it. (test_proxy_rt.py runs in stage offline, test_purity.py in
stage purity.)

SUITES below names them. Each runs one at a time as

    testrun.py -- quietlock.py run --who ... --what ... -- <the script> --build <x64_out> --lua-dir <game_dir>
                                                            --scratch <a folder of its own>

testrun.py (ticket 5216) is outermost: nothing the suite starts can raise an error box, and a time limit that ends it
ends everything it started. Each suite is recorded as it passes; a resume with the same inputs keeps the passed ones.

The stage FAILS (never skips, never passes in silence):
  - a build file a suite needs is missing:        "not run: <suite>: the build ... has no <file>"
  - an exit code other than 0 (a missing compiler, or a program that does not compile, is a failed check: exit 1); the
    suite's first FAIL lines are in the error
  - the time limit
  - exit 0 without the summary line "<suite>: N/N checks passed", or with fewer checks than the suite's floor: a suite
    that lost a part of itself prints a smaller N/N and exits 0. The floor is the count on main: a suite that gets
    smaller on purpose changes it here in the same commit, and the commit message says so.
A missing script stops the take as "not built yet" (take_release.not_built_yet).

What may be in SUITES: a script whose every case names its files under --scratch. Besides, the stage sets
VPPROXY_TEST_CONFIG_INI and VP64_OPTIONS to files under its own folder that do not exist, so a case that forgets them
cannot reach the Documents folder (ticket 5198). test_cfgini.py and test_vp64helper.py run in stages/proxytests.py
(tickets 5814 and 5830; since 5815 and 5816 no case of theirs depends on the player's files or on a running game).

Not a stage of take_release.py's own plans; the tiers run it through tools/release/tiers/stages/proxysuites.py.

OTHER LISTS (ticket 5814). stages/proxytests.py (proxy/tests) and stages/servertests.py (the server's host tests), stages
of the intermediate tier, are lists of Suite run by run_list() here, under the same rules. Four things differ:
  - a suite of theirs names its script, its arguments ({x64_out}, {x64_src} and {game_dir} in one are the take's own
    folders) and, where the script does not print "<name>: N/N passed", how its summary line and its passed parts read;
  - what a suite needs beside the build (`needs`, and every path its arguments name) is looked for before it starts: a
    missing one fails as "not run: <suite>: ..." with the way to get it;
  - a suite with `short_names` needs a volume that makes 8.3 short names: when the take's folder is on one that makes
    none (F: of the workstation), its own folder is made under SHORT_NAMES, one for each take, and removed when it
    passed; without such a volume it fails as "not run";
  - the stage goes on after a red suite and names every red one at its end; a resume runs those again and no other.
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

import settings
from stages import _common
from take_release import REPO, StageResult, not_built_yet

DEPENDS = ['build']
ISSUE = '5797'
TIMEOUT_RC = -9      # take_release.Ctx.run's exit code of a command it stopped at its time limit
DLL = 'CvGameCore_Expansion2.dll'
SHORT_NAMES = Path('C:/c5-64bit-work/take-short-names')   # own_folder()
# the files of the build output (x64_out) a suite with `build` reads; a tuple: one of them (ticket 5135's two names)
BUILT = (f'bin/{DLL}', ('bin/VP64Server.exe', 'bin/server.exe'), f'proxy/bin/{DLL}', 'gen/common/vp_ids.gen.h')


@dataclass(frozen=True)
class Suite:
    name: str            # take_release.default_tools' key, and the name in its summary line
    floor: int           # the number of checks on main; fewer is a suite that lost a part
    minutes: int         # the time limit
    build: bool = True   # takes --build and --lua-dir
    args: tuple = ('--asan',)
    # ticket 5814, the other lists (HostSuite below):
    script: str = ''     # the repository path of the script; '': take_release.default_tools()[name]
    scratch: str = '--scratch'   # the option that names its own folder; '': it takes none (it writes nothing)
    env: tuple = ()      # ((variable, value), ...)
    needs: tuple = ()    # ((path, the way to get it), ...): files that are not in the repository or the build
    summary: str = ''    # the summary line of a passed run (a regular expression), when it is not "<name>: N/N passed"
    short_names: bool = False   # its folder must lie on a volume that makes 8.3 short names (ticket 5830)
    count: str = ''      # with `summary`: one passed part (its group 1 a number of checks, else one for each match)


def HostSuite(name, floor, minutes, script, args=(), **kw):
    """A suite of the lists of ticket 5814: --build and --lua-dir only where `args` says so."""
    return Suite(name, floor, minutes, build=False, args=tuple(args), script=script, **kw)


# the counts of 2026-12-19 on main a9a46d023 (ticket 5797's measured runs, twice the same)
SUITES = (
    Suite('test_proxy_session', 271, 30),
    Suite('test_proxy_pack', 80, 15),
    Suite('test_vp_adapters', 11, 10, build=False),
)


def missing(out: Path, s: Suite) -> list:
    """The files of the build output the suite reads that are not there."""
    if not s.build:
        return []
    names = [f if isinstance(f, tuple) else (f,) for f in BUILT]
    return [' or '.join(f) for f in names if not any((Path(out) / n).is_file() for n in f)]


def places(ctx) -> dict:
    """What an argument, a variable or a need of a HostSuite may name: the take's own folders and the local settings."""
    b = ctx.outputs('build')
    local = {}
    for k in ('exe_tables', 'render_game_dir'):
        try:
            local[k] = settings.get(k)
        except settings.SettingError:
            local[k] = None
    return {'x64_out': b.get('x64_out'), 'x64_src': b.get('x64_src'), 'game_dir': getattr(ctx.desc, 'game_dir', None),
            **local}


FROM = {'x64_out': 'a file of the take\'s build: run the build stage again',
        'x64_src': 'the DLL source the build stage used (its output x64_src)',
        'game_dir': 'the release descriptor\'s game folder (tools/release/descriptor.py game_dir, this machine\'s copy)',
        'exe_tables': 'the local EXE address tables: setting exe_tables (deps/local-settings.ini or C5_EXE_TABLES, '
                      'tools/release/settings.py)',
        'render_game_dir': 'a whole game folder, read only: setting render_game_dir (deps/local-settings.ini or '
                           'C5_RENDER_GAME_DIR, tools/release/settings.py)'}
PLACE_RE = re.compile(r'\{(\w+)\}')


def filled(text: str, where: dict) -> str:
    return PLACE_RE.sub(lambda m: str(where[m.group(1)]), str(text))


def absent(s: Suite, where: dict) -> list:
    """['<path> (the way to get it)', ...]: every path of the suite's arguments, variables and needs that is not there."""
    out = []
    for text, how in [(a, None) for a in s.args if PLACE_RE.search(str(a))] + \
                     [(v, None) for _, v in s.env if PLACE_RE.search(str(v))] + list(s.needs):
        key = next(iter(PLACE_RE.findall(str(text))), None)
        how = how or FROM.get(key, '')
        if key and not where[key]:
            out.append(f'{key} is not set ({how})')
        elif not Path(filled(text, where)).exists():
            out.append(f'{filled(text, where)} is missing ({how})')
    return list(dict.fromkeys(out))


def counted(s: Suite, text: str) -> dict:
    """{'passed', 'checks'} of a run's own summary, {} without one."""
    m = None
    if s.summary:
        for m in re.finditer(s.summary, text, re.M):
            pass
        if not m:
            return {}
        n = sum(int(x.group(1)) if x.groups() else 1 for x in re.finditer(s.count, text, re.M))
        return {'passed': n, 'checks': n}
    for m in re.finditer(rf'^{re.escape(s.name)}: (\d+)/(\d+) (?:checks )?passed', text, re.M):
        pass
    return {'passed': int(m.group(1)), 'checks': int(m.group(2))} if m else {}


def makes_short_names(folder: Path) -> bool:
    """Whether the volume of the folder gives a new long name an 8.3 short one (asked with a folder made for it)."""
    import ctypes
    try:
        folder.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='short name probe ', dir=folder) as d:
            buf = ctypes.create_unicode_buffer(1024)
            n = ctypes.windll.kernel32.GetShortPathNameW(d, buf, 1024)
            return 0 < n < 1024 and Path(buf.value).name.lower() != Path(d).name.lower()
    except OSError:
        return False


def own_folder(s: Suite, base: Path):
    """The suite's own folder, or None when it needs short names and no volume here makes them."""
    if not s.short_names or makes_short_names(base):
        return base / s.name
    if not makes_short_names(SHORT_NAMES):
        return None
    return SHORT_NAMES / hashlib.sha256(str(base).lower().encode('utf-8')).hexdigest()[:12] / s.name


def verdict(s: Suite, rc: int, text: str):
    """(why it did not pass or None, {'passed', 'checks'}) of one finished run."""
    got = counted(s, text)
    if rc == TIMEOUT_RC:
        return f'stopped at its time limit of {s.minutes} min', got
    if rc != 0:
        fails = [ln.strip() for ln in text.splitlines() if ln.startswith('FAIL')]
        return (f'exit {rc}' + (f', {got["passed"]}/{got["checks"]} checks passed' if got else ', no summary line')
                + (': ' + ' | '.join(x[:240] for x in fails[:4]) if fails else '')), got
    if not got:
        return 'exit 0 without its summary line', got
    if got['passed'] != got['checks']:
        return f'exit 0 with {got["passed"]}/{got["checks"]} checks passed', got
    if got['checks'] < s.floor:
        return (f'exit 0 with {got["checks"]} checks, fewer than its floor of {s.floor}: a part of the suite did not '
                'run (a smaller suite changes the floor in its list, tools/release/stages/, in the same commit)'), got
    return None, got


def inputs(ctx):
    return inputs_of(SUITES)


def inputs_of(suites):
    return {'suites': [[s.name, s.floor, list(s.args)] for s in suites]}


def tool(ctx, s: Suite) -> list:
    """The suite's command: take_release's tool of its name (a test's stand-in too), else its own script."""
    if s.script and s.name not in ctx._d.tools:
        return [sys.executable, '-I', '-X', 'utf8', str(REPO / s.script)]
    return ctx.tool(s.name)


def tool_missing(ctx, s: Suite):
    p = next((Path(x) for x in tool(ctx, s) if str(x).endswith('.py') and os.path.isabs(str(x))), None)
    return None if p is None or p.is_file() else p


def command(ctx, s: Suite, out: Path, scratch: Path, what: str) -> list:
    cmd = ctx.tool('testrun') + ['--'] + ctx.tool('quietlock') + ['run', '--who', ctx.who, '--what', what, '--']
    cmd += tool(ctx, s) + ([s.scratch, scratch] if s.scratch else [])
    cmd += [filled(a, places(ctx)) for a in s.args] if s.script else list(s.args)
    if s.build:
        cmd += ['--build', out]
        if getattr(ctx.desc, 'game_dir', None):   # the toolkit's copy of the game's lua51_Win32.dll, named outright
            cmd += ['--lua-dir', ctx.desc.game_dir]
    return cmd


def run(ctx):
    return run_list(ctx, SUITES, 'proxysuites', ISSUE)


def run_list(ctx, suites, group, issue, *, keep_going=False):
    """Run a list of suites, one at a time, below normal priority (quietlock.py run). keep_going (the lists of ticket
    5814): a red suite does not end the stage; the error names them all."""
    out = Path(ctx.outputs('build')['x64_out'])
    prev = ctx.previous_outputs().get('checks') or {}
    base = ctx.scratch(group)
    nowhere = base / 'no-such-documents'
    env = {**os.environ, 'VPPROXY_TEST_CONFIG_INI': str(nowhere / 'config.ini'),
           'VP64_OPTIONS': str(nowhere / 'VP64Options.ini')}
    env.pop('C5_DOCUMENTS', None)
    done, red = {}, []
    for s in suites:
        if prev.get(s.name, {}).get('pass'):
            done[s.name] = prev[s.name]
            continue
        gone = tool_missing(ctx, s)
        if gone:
            return not_built_yet(issue, f'{gone} missing')
        where = places(ctx) if s.script else {}
        gone = [f'the build {out} has no {", ".join(missing(out, s))}'] if missing(out, s) else absent(s, where)
        own = own_folder(s, base)
        if own is None:
            gone = gone + [f'neither the volume of {base} nor that of {SHORT_NAMES} makes 8.3 short names']
        if gone:
            why = f'not run: {s.name}: {"; ".join(gone)}'
            if not keep_going:
                return StageResult.failed(why, checks=done)
            red.append(why)
            done[s.name] = {'pass': False, 'why': why}
            ctx.partial(checks=done)
            continue
        what = f'{ctx.who} {ctx.tag} {group} {s.name}'
        # gated=True: the command holds quietlock.py itself, inside testrun.py
        r = ctx.run(command(ctx, s, out, _common.fresh_dir(own), what), name=s.name, what=what, gated=True,
                    env={**env, **{k: filled(v, where) for k, v in s.env}}, timeout=s.minutes * 60)
        why, got = verdict(s, r.rc, r.text)
        done[s.name] = {'rc': r.rc, 'pass': why is None, 'seconds': round(r.seconds), **got, 'log': str(r.log)}
        ctx.partial(checks=done)
        if not why and not own.is_relative_to(base):
            shutil.rmtree(own.parent, ignore_errors=True)
        if why:
            red.append(f'{s.name}: {why}; {r.log}')
            if not keep_going:
                break
    if red:
        n = f'{len(red)} of {len(suites)} suites: ' if keep_going else ''
        return StageResult.failed(n + ' || '.join(red), checks=done)
    return StageResult.ok(checks=done)
