"""Offline test of ticket 5734: the VP64 table and the opening of the in-game options screen (proxy/src/proxy_vp64_menu.cpp,
proxy_vp64_menu.h) against stock Lua 5.1.4 built from source (tools/x64-dll/lua51/fetch.py) with a stand-in InGame
environment and a stand-in screen. Nothing is played; no game is started; nothing of the game's files is read.

    python -I proxy/tests/vp64_menu/test_vp64_menu.py --scratch <empty or new dir, ASCII> [--no-asan] [--only-negative] [-v]

1. proxy    vp64_menu_test.cpp with the real frame hook, options path and table, built with the proxy's toolchain
            (clang-cl -m32, VC9 headers, /MT) and run in <scratch>/run-proxy; then once with --expect-fail (exit 1, one more
            FAIL line, the summary one short).
2. list     the list VP64.GetList() gave (list.tsv) against tools/installer/options_schema.py's tree for the same option table
            (schema.tsv and default.ini, written by server/src/srv_write_options.cpp in the same program) with the option set
            of Release-5.5.1: option by option the order, kind, range, choices, parent, depth, default, shipped value and the
            help's words. Negative: each of a set of changed lists must be found different. Ticket 6111: VP64.GetPresets()
            (presets.tsv) against tools/installer/option_presets.py's reading of options/include/vp64_presets.h.
3. asan     1 and 2 under MSVC /fsanitize=address (x86), with a canary that must be caught, under shell/tools/memcap.py.
4. sources  ticket 5834: the same file built with VP64_MENU_REAL_SOURCES (real_sources.h): GetState's `ineffect` through the
            product's apply step, sinks, fights' core and overlays' owner; with the proxy's toolchain, --expect-fail, ASan, and
            (negative) once per changed source (MUTANTS): each must fail a check.
The options file of every run is <scratch>/run-*/opt/VP64Options.ini, named through VP64_OPTIONS by the program, which ends
(exit 3) before any read or write when the product's resolver does not give that path; the player's own file is never opened.
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
sys.path.insert(0, str(REPO / 'tools' / 'x64-dll' / 'lua51'))
sys.path.insert(0, str(REPO / 'tools' / 'installer'))
import toolchain as tc  # noqa: E402
import fetch  # noqa: E402
import options_schema as osch  # noqa: E402
import option_presets  # noqa: E402

SRC = REPO / 'proxy' / 'src'
OPTIONS = REPO / 'options'
EMIT_HEADER = REPO / 'tools' / 'exebuild' / 'emit_header.py'
RELEASE = REPO / 'tools' / 'release' / 'releases' / 'Release-5.5.1.json'
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
LUA_SKIP = {'lua.c', 'luac.c', 'print.c'}
FIELDS = ('key', 'section', 'title', 'kind', 'default', 'shipped', 'min', 'max', 'maxbytes', 'category', 'parent', 'depth',
          'group', 'mp', 'changeable', 'help')
CATEGORY = {0: '-', 1: 'switch', 2: 'bugfix', 3: 'visual', 4: 'gameplay'}
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''), flush=True)
    return ok


def include_flags(s, lua_src):
    """The include folders; the build table's header (proxy_livereload.cpp) is emitted as test_livereload.py does."""
    d = s / 'gen-exebuild'
    if not (d / 'vp_exe_tables.gen.h').is_file():
        d.mkdir(parents=True, exist_ok=True)
        cp = subprocess.run([sys.executable, '-I', str(EMIT_HEADER), '--out', str(d)], capture_output=True, text=True,
                            errors='replace')
        if not check('exebuild: the EXE address header emitted (setting exe_tables / C5_EXE_TABLES)',
                     cp.returncode == 0 and (d / 'vp_exe_tables.gen.h').is_file(), (cp.stdout + cp.stderr)[-1500:]):
            raise SystemExit(1)
    return ['/I' + str(p) for p in (SRC, REPO / 'proxy' / 'include', OPTIONS / 'include', REPO / 'server' / 'src',
                                    REPO / 'exebuild' / 'include', d, lua_src)]


def sources(lua_src):
    return [HERE / 'vp64_menu_test.cpp', SRC / 'proxy_vp64_menu.cpp', SRC / 'proxy_livereload.cpp', SRC / 'proxy_options.cpp',
            OPTIONS / 'src' / 'vp64_options.cpp', OPTIONS / 'src' / 'vp64_ini_writer.cpp',
            REPO / 'server' / 'src' / 'srv_write_options.cpp'] + \
        sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


REAL = ['proxy_live_apply.cpp', 'proxy_live_sinks.cpp', 'proxy_route_s.cpp', 'proxy_ui_bridge.cpp']
REAL_FLAGS = ['/DVP64_MENU_REAL_SOURCES', '/DVP_ROUTE_S_OFFLINE', '/I' + str(REPO / 'shell' / 'common')]

# (what, file, its text, the text in its place): each text is there once, and each copy must fail the program (ticket 5834)
MUTANTS = [
    ('the fights\' sentence never given', 'proxy_live_sinks.cpp', '		switch (ProxyRouteS::GivenUp())\n', '		switch (ProxyRouteS::kNotGivenUp)\n'),
    ('only a disarm counts', 'proxy_route_s.cpp', 's == kNotArmed || s == kDisarmed ?', 's == kDisarmed ?'),
    ('the arc and the path exchanged', 'proxy_live_sinks.cpp', 'OverlayNotInEffect(ProxyUiBridgeRt::kOverlayPath)', 'OverlayNotInEffect(ProxyUiBridgeRt::kOverlayArc)'),
    ('an overlay stays out of effect once ready', 'proxy_ui_bridge.cpp', '	m_ready = in.ready;\n', ''),
    ('a refused value not kept', 'proxy_live_apply.cpp', '	KeepRefused();      // ticket 5834: a value refused now (5936: or held)\n', ''),
    ('a refused value never forgotten', 'proxy_live_apply.cpp', '	KeepRefused();      // ticket 5834: a refused value that the file gave up\n', ''),
    ('said for the value 0 too', 'proxy_live_apply.cpp', '	else if (want != 0)\n', '	else\n'),
    ('the server\'s refusal said twice', 'proxy_live_apply.cpp', 'refused == want) return false;\n	Kept', 'refused == want && false) return false;\n	Kept'),
    ('the screen not told', 'proxy_live_apply.cpp', '(mark ^ (unsigned)GivenUpNow(kGivenUpOptions[i])) * 16777619u', 'mark'),
    # ticket 5936
    ('5834\'s mark: an even factor per option', 'proxy_live_apply.cpp', '(mark ^ (unsigned)GivenUpNow(kGivenUpOptions[i])) * 16777619u', 'mark * kWhyNotCount + (unsigned)GivenUpNow(kGivenUpOptions[i])'),
    ('a held value not said', 'proxy_live_apply.cpp', 'kept.held == want', 'false'),
    ('said although ServerRenderer = 0', 'proxy_live_apply.cpp', 'now.ServerRenderer() == 0', 'false'),
    ('said although ServerCombat = 0', 'proxy_live_apply.cpp', 'now.ServerCombat() == 0', 'false'),
    ('the refused title kept for ever', 'proxy_live_apply.cpp', 'g_keptTitle.refused = g_titleRefused;', 'g_keptTitle.refused = true;'),
    ('the picture not asked for', 'proxy_live_sinks.cpp', 'if (!ProxyShellOverlay::CanHandOver(noPicture, sizeof(noPicture))) return kWhyNoPicture;', ''),
    ('the two parts of the minimap exchanged', 'proxy_live_sinks.cpp', 'ProxyMinimapFog::ReaderState() ==', 'ProxyMinimapFog::CurrentState() =='),
]


def real_sources(lua_src):
    return sources(lua_src) + [SRC / n for n in REAL]


def release_set():
    return json.loads(RELEASE.read_text(encoding='utf-8'))['options']


def run_folder(s, name):
    d = s / name
    if d.exists():
        shutil.rmtree(d)   # this script's own folder of an earlier run
    (d / 'pack').mkdir(parents=True)
    rows = [f'{sec}\t{key}\t{int(v)}' for sec, keys in release_set().items() for key, v in keys.items()]
    (d / 'pack' / 'release-options.txt').write_bytes(('\r\n'.join(['# of ' + RELEASE.name] + rows) + '\r\n').encode('ascii'))
    return d


# ------------------------------------------------------------------------------------------------ the list

def expected(d):
    """The rows options_schema.py's page gives, as dicts of FIELDS (group and mp None: the schema has neither) + choices."""
    option_set = {(sec.lower(), key.lower()): int(v) for sec, keys in release_set().items() for key, v in keys.items()}
    page = osch.build_page((d / 'schema.tsv').read_bytes().decode('utf-8'), (d / 'default.ini').read_bytes().decode('ascii'),
                           option_set, 'i3')
    rows = []
    for it in page.items:
        if it[0] == 'S':
            continue
        o = page.opts[it[2]]
        text = o.text is not None
        vals = [] if text else osch.value_lines(o)
        taken, help_lines = False, []
        for ln in o.help.split('\n'):
            if not text and osch.VALUE_RE.match(ln):
                taken = True
            elif not (taken and ln.startswith('   ') and ln.strip()):
                taken = False
                help_lines.append(ln)
        rows.append(dict(
            key=o.key, section=o.section, title=o.title, kind='text' if text else 'check' if o.binary else 'choice',
            default=o.text if text else str(o.default), shipped=o.text if text else str(o.start),
            min='-' if text else str(o.min), max='-' if text else str(o.max), maxbytes=str(osch.TEXT_MAX_BYTES) if text else '-',
            category=CATEGORY[o.category], parent=o.parent or '-', depth=str(it[1] - 1), group=None, mp=None,
            changeable='false' if o.locked else 'true', help=' '.join(' '.join(help_lines).split()),
            choices=[(lo, hi, cap.split(' = ', 1)[1], txt) for lo, hi, cap, txt in vals]))
    return rows


def given(text):
    rows = []
    for ln in text.split('\n'):
        if not ln:
            continue
        f = [osch.unescape(x) for x in ln.split('\t')]
        r = dict(zip(FIELDS, f))
        c = f[len(FIELDS):]
        r['choices'] = [(int(c[i]), int(c[i + 1]), c[i + 2], c[i + 3]) for i in range(0, len(c), 4)]
        rows.append(r)
    return rows


def differences(want, got):
    out = []
    if [r['key'] for r in want] != [r['key'] for r in got]:
        out.append('the keys or their order differ: %s / %s' % ([r['key'] for r in want], [r['key'] for r in got]))
        return out
    for w, g in zip(want, got):
        for k in FIELDS + ('choices',):
            a, b = w[k], g[k]
            if k == 'group':
                a = b if b in tuple('ABCDE') else 'A..E'
            elif k == 'mp':
                a = b if b in ('match', 'picture', 'unknown') else 'match, picture or unknown'
            elif k == 'help':
                b = ' '.join(b.split())
            if a != b:
                out.append('%s.%s: the page has %r, the list %r' % (w['key'], k, a, b))
    return out


def test_list(label, d):
    if not check('%s: list.tsv, schema.tsv and default.ini are there' % label,
                 all((d / n).is_file() for n in ('list.tsv', 'schema.tsv', 'default.ini'))):
        return
    want, got = expected(d), given((d / 'list.tsv').read_bytes().decode('utf-8'))
    diff = differences(want, got)
    check('%s: GetList equals the installer page\'s tree, option by option (%d options)' % (label, len(want)),
          not diff and len(want) > 40, '; '.join(diff)[:1500])

    def changed(fn):
        rows = given((d / 'list.tsv').read_bytes().decode('utf-8'))
        fn(rows)
        return bool(differences(want, rows))

    choice = next(i for i, r in enumerate(got) if r['kind'] == 'choice')
    child = next(i for i, r in enumerate(got) if r['parent'] != '-')
    cases = {
        'two rows swapped': lambda r: r.insert(0, r.pop(1)),
        'a row left out': lambda r: r.pop(),
        'a shipped value': lambda r: r[0].update(shipped='7'),
        'a parent': lambda r: r[child].update(parent='-'),
        'a kind': lambda r: r[choice].update(kind='check'),
        'a choice left out': lambda r: r[choice]['choices'].pop(),
        'a group': lambda r: r[0].update(group='F'),
    }
    missed = [n for n, fn in cases.items() if not changed(fn)]
    check('%s (negative): each of %d changed lists is found different' % (label, len(cases)), not missed, ', '.join(missed))
    unesc = lambda t: t.replace('\\n', '\n')  # noqa: E731
    presets, order = {}, []
    for ln in (d / 'presets.tsv').read_bytes().decode('utf-8').splitlines():
        f = ln.split('\t')
        if f[0] == 'preset':
            order.append(f[1])
            presets[f[1]] = {'id': f[1], 'name': unesc(f[2]), 'text': unesc(f[3]), 'values': {}}
        else:
            presets[f[0]]['values'][f[1]] = int(f[2])
    check('%s: GetPresets equals the header as tools/installer/option_presets.py reads it' % label,
          [presets[i] for i in order] == option_presets.presets(), str(presets)[:600])


# ------------------------------------------------------------------------------------------------ building and running

def run_unit(argv, label, s, name, env=None, expect_fail=False, with_list=True):
    d = run_folder(s, name)
    args = [str(a) for a in argv] + [str(d)] + (['--expect-fail'] if expect_fail else []) + (['-v'] if VERBOSE else [])
    cp = subprocess.run(args, capture_output=True, text=True, errors='replace', cwd=str(d), env=env, timeout=900)
    out = cp.stdout + cp.stderr
    (d / 'output.txt').write_text(out, encoding='utf-8', errors='replace')
    m = re.search(r'vp64_menu_test: (\d+)/(\d+) checks passed', out)
    if expect_fail:
        check('%s (negative, --expect-fail): exit code 1, one FAIL line, the summary one short' % label,
              cp.returncode == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and
              out.count('FAIL the deliberate failure') == 1, 'exit %d; %s' % (cp.returncode, out[-1500:]))
        return
    for ln in out.splitlines():
        if ln.startswith(('FAIL', 'note:')) or VERBOSE:
            print('    ' + ln)
    check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % cp.returncode),
          cp.returncode == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-2000:])
    if with_list:
        test_list(label, d)


def test_proxy_toolchain(s, lua_src, only_negative):
    d = s / 'proxy'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'vp64_menu_test.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                       include_flags(s, lua_src) + [str(x) for x in sources(lua_src)] + ['/Fe' + str(exe)], cwd=str(d))
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers)', cp.returncode == 0 and exe.exists(),
                 (cp.stdout + cp.stderr)[-3000:]):
        return
    if not only_negative:
        run_unit([exe], 'proxy toolchain', s, 'run-proxy')
    run_unit([exe], 'proxy toolchain', s, 'run-negative', expect_fail=True)


def build_real(s, lua_src, name, srcs):
    d = s / name
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'real_sources.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] + REAL_FLAGS +
                       include_flags(s, lua_src) + [str(x) for x in srcs] + ['/Fe' + str(exe)], cwd=str(d))
    return exe if check('%s: built (clang-cl -m32, VC9 headers)' % name, cp.returncode == 0 and exe.exists(),
                        (cp.stdout + cp.stderr)[-3000:]) else None


def test_real(s, lua_src, only=None, mutants=True):
    """Part 4 (ticket 5834)."""
    if only is None:
        exe = build_real(s, lua_src, 'sources', real_sources(lua_src))
        if not exe:
            return
        run_unit([exe], 'sources', s, 'run-sources', with_list=False)
        run_unit([exe], 'sources', s, 'run-sources-negative', expect_fail=True)
    for i, (what, name, old, new) in enumerate(MUTANTS if mutants else []):
        if only is not None and i + 1 not in only:
            continue
        label = 'changed source %d' % (i + 1)
        text = (SRC / name).read_text(encoding='utf-8')
        if not check('%s (negative): the place of "%s" is there once' % (label, what), text.count(old) == 1, str(text.count(old))):
            continue
        bad = s / ('mutant%d' % (i + 1)) / name
        bad.parent.mkdir(parents=True, exist_ok=True)
        bad.write_text(text.replace(old, new), encoding='utf-8')
        exe = build_real(s, lua_src, 'mutant%d' % (i + 1), [bad if x.name == name else x for x in real_sources(lua_src)])
        if not exe:
            continue
        d = run_folder(s, 'run-mutant%d' % (i + 1))
        cp = subprocess.run([str(exe), str(d)], capture_output=True, text=True, errors='replace', cwd=str(d), timeout=900)
        fails = [ln for ln in cp.stdout.splitlines() if ln.startswith('FAIL')]
        check('%s (negative): %s: found' % (label, what), cp.returncode == 1 and fails, 'exit %d' % cp.returncode)
        if VERBOSE and fails:
            print('    ' + fails[0][:200])


def vcvars_env(arch):
    out = subprocess.run('call "%s" %s >nul && set' % (VCVARSALL, arch), shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    if out.returncode:
        return None
    return dict(ln.split('=', 1) for ln in out.stdout.splitlines() if ln.find('=') > 0)


def test_asan(s, lua_src):
    env = vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + \
        include_flags(s, lua_src)
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('vp64_menu_test.exe', sources(lua_src), flags),
                          ('real_sources.exe', real_sources(lua_src), flags + REAL_FLAGS)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True,
                        errors='replace')
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    run_unit(memcap + [d / 'vp64_menu_test.exe'], 'asan', s, 'run-asan', env=env)
    run_unit(memcap + [d / 'real_sources.exe'], 'asan, sources', s, 'run-asan-sources', env=env, with_list=False)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--only-negative', action='store_true', help='only the --expect-fail run of part 1 (no asan)')
    ap.add_argument('--only-sources', action='store_true', help='only part 4 without its ASan run')
    ap.add_argument('--no-mutants', action='store_true', help='part 4 without the changed sources (one build each, about 20 s)')
    ap.add_argument('--lua-tarball', default=None, help='an explicit Lua 5.1.4 tarball (else fetch.py finds it)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    if not str(s).isascii():
        raise SystemExit('--scratch must be ASCII')
    s.mkdir(parents=True, exist_ok=True)
    lua_src = Path(fetch.ensure_lua(s / 'lua', tarball=a.lua_tarball))
    check('lua 5.1.4 source unpacked (%s)' % lua_src, (lua_src / 'lapi.c').exists())
    if not a.only_sources:
        test_proxy_toolchain(s, lua_src, a.only_negative)
    if not a.only_negative:
        test_real(s, lua_src, mutants=not a.no_mutants)
    asan = not a.no_asan and not a.only_negative and not a.only_sources
    if asan:
        test_asan(s, lua_src)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_vp64_menu: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), '' if asan else ' (asan NOT run)'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
