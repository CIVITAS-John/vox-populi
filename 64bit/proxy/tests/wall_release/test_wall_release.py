"""Offline test of the city walls' buffers given back at the end of a game (ticket 5872, K89): proxy/src/proxy_wall_release.cpp, its
hook proxy_wall_release_hook.cpp and the watch on the two buffer pools, proxy_pool_guard.cpp, driven by wall_release_test.cpp on a
fake EXE image laid from the build table and a small model of the pools. No game is started and nothing of the EXE is read.
Written 2026-12-20 after proxy/tests/drawlists/test_drawlists.py; every run of the program is on a hidden desktop (COMMON rule 14).

    python -I proxy/tests/wall_release/test_wall_release.py --scratch <dir> [--src <DLL source>] [--no-asan] [--no-mutants] [-v]

Needs the local build tables of this checkout's catalogue (setting exe_tables / C5_EXE_TABLES; tools/exebuild/
gen_table.py for both builds): the emitted vp_exe_tables.gen.h goes to <scratch>/gen-exebuild.

1. proxy    built with the proxy's toolchain (clang-cl -m32, VC9 headers, /MT, /W3, no warning in the three files), run in full
            (the fault without the mend first: the pools run out), then with --expect-fail (exit 1, one FAIL line, one short).
2. mutants  one rule taken out, in <scratch> only; the program must fail in the named case (MUTANTS below).
3. asan     the same as 1 under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9).
4. gen      with --src: gen_runtime.py run with and without its RETURN_ADDRESS_HOOKS entry: only the declaration and the one call of
            ICvPreGame2's setGameStarted differ; the test's stand-in header declares the two functions as the generated one does.
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import difflib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall, exebuild_flags)

SRC = REPO / 'proxy' / 'src'
OPT = REPO / 'options'
MINE = ('proxy_wall_release.cpp', 'proxy_wall_release_hook.cpp', 'proxy_pool_guard.cpp')
FIXED = [HERE / 'wall_release_test.cpp', OPT / 'src' / 'vp64_options.cpp']
INC = ['/I' + str(HERE / 'fake'), '/I' + str(SRC), '/I' + str(OPT / 'include')]
EXE = 'wall_release_test.exe'
RESULTS = []
VERBOSE = False
DESKS = {}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def run(argv, out, cwd, env=None, timeout=300):
    desk = DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5872'))
    p = rt.OnDesktop(desk.name, [str(a) for a in argv], dict(env) if env is not None else dict(os.environ), out, cwd=cwd)
    rc = p.wait(timeout)
    return rc, p.text()


def run_unit(argv, label, cwd, out, env=None, expect_fail=False):
    rc, text = run(list(argv) + (['--expect-fail'] if expect_fail else []) + (['-v'] if VERBOSE else []), out, cwd, env)
    m = re.search(r'wall_release_test: (\d+)/(\d+) checks passed', text)
    if expect_fail:
        return check('%s (negative, --expect-fail): exit code 1, one FAIL line, the summary one short' % label,
                     rc == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and text.count('FAIL line') == 1,
                     'exit %s; %s' % (rc, text[-1500:]))
    for ln in text.splitlines():
        if ln.startswith(('FAIL', 'measure:', 'note:')) or VERBOSE:
            print('    ' + ln)
    return check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %s)' % rc),
                 rc == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in text, text[-2000:])


def clang(s, d, mine, warn):
    exe = d / EXE
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '/W3' if warn else '-Wno-everything', '-fuse-ld=lld',
                                  '/D_CRT_SECURE_NO_WARNINGS'] + INC + rt.exebuild_flags(s) + [str(x) for x in FIXED + mine] +
                          ['/Fe' + str(exe)], cwd=str(d))
    return exe, cp.returncode == 0 and exe.exists(), cp.stdout + cp.stderr


def test_proxy_toolchain(s):
    d = s / 'proxy'
    d.mkdir(parents=True, exist_ok=True)
    exe, ok, out = clang(s, d, [SRC / f for f in MINE], True)
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers, /MT, /W3)', ok, out[-3000:]):
        return
    warn = [ln for ln in out.splitlines() if 'warning' in ln and ('proxy_wall' in ln or 'proxy_pool' in ln)]
    check('proxy toolchain: no warning in the three files', not warn, '\n'.join(warn))
    run_unit([exe], 'proxy toolchain', d, s / 'unit.out')
    run_unit([exe], 'proxy toolchain', d, s / 'unit_fail.out', expect_fail=True)


W, H, G = MINE
# (name, file, the text taken out, what stands in its place, a piece of a FAIL line); more than one place: tuples
MUTANTS = (
    ('nothing', W, '\t\tg_release(g_system, &i, 0);\n', '', 'with the mend'),
    ('always', H, 'if (Vp64Opt::Extra(now, Vp64Opt::kFixWallBuffers).on) ', '', 'without the mend (0): nothing of it is called'),
    ('rawkey', H, 'Vp64Opt::Extra(now, Vp64Opt::kFixWallBuffers).on', 'now.Get(Vp64Opt::kFixWallBuffers)', 'without the mend (bugfixes off)'),
    ('true', H, 'if (!started)', '', 'the value true'),
    ('forward', H, '\tProxyFwd_ICvPreGame2_setGameStarted(self, started);\n', '\tif (started) ProxyFwd_ICvPreGame2_setGameStarted(self, started);\n',
     'each end goes to the server'),
    ('site', W, 'if (reinterpret_cast<uintptr_t>(returnsTo) != g_endReturn) return;', '', 'a game is hosted'),
    ('thread', W, 'if (GetCurrentThreadId() != mainThread)', 'if (mainThread == 7)', 'another thread'),
    ('noframe', W, 'if (mainThread == 0)', 'if (mainThread == 7)', 'no frame shown yet'),
    ('free', W, 'if ((Word(slot + kFlags) >> 31) != 0 || n == 0) continue;', 'if (n == 0) continue;', 'free slots and cities'),
    ('limit', W, 'if (n >= p.numbers)', 'if (n > p.numbers)', 'surprise 2'),
    ('holders', W, 'if (p.counts[n] != 1)', 'if (p.counts[n] == 0)', 'surprise 1'),
    ('none', W, 'if (p.counts[n] != 1)', 'if (p.counts[n] > 1)', 'surprise 0'),
    ('buffer', W, 'if (p.buffers && p.buffers[n] == 0)', 'if (p.buffers && p.buffers[n] == 1)', 'surprise 3'),
    ('twice', W, 'if ((seen[n / 8] >> (n % 8)) & 1)', 'if (n == 0)', 'surprise 4'),
    ('kinds', W, '\t\tmemset(seen, 0, sizeof(seen));\n', '\t\tif (k == 0) memset(seen, 0, sizeof(seen));\n', 'with the mend'),
    ('list', W, ('count > kMaxCities || ', 'wanted[kMaxCities]'), ('', 'wanted[2 * kMaxCities]'), 'surprise 6'),   # with room, or it dies anywhere
    ('fields', W, 'if (Word(slot + kRecord) != 0 || Word(slot + kVertex) != 0 || Word(slot + kIndex) != 0)', 'if (count == 0)',
     'a release that leaves field'),
    ('refused', W, '\tif (g_refused) return;\n\tif (!g_ready) Install();\n', '\tif (!g_ready) Install();\n', 'no second line'),
    ('bytes', W, 'if (!VpExeCheckSigsOn(build, base, kSigs, (int)(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))', 'if (build == -5)',
     'changed: refused'),
    ('carried', W, 'if (!ProxyExe::Va(build, kNeed[i]))', 'if (build == -5)', 'is not carried: refused'),
    ('guard-at', G, 'if (v < kSayAt && i < kSayAt) return;', 'if (v <= kSayAt && i <= kSayAt) return;', 'guard: 5,530 live'),
    ('guard-index', G, 'if (v < kSayAt && i < kSayAt) return;', 'if (v < kSayAt) return;', 'guard: 5,530 live'),
    ('guard-once', G, '\tg_said = true;\n', '', 'guard: said once'),
    ('guard-again', G, 'void GameEnded() { g_left = kFrames; }', 'void GameEnded() {}', 'guard: 5,530 live'),
    ('guard-bytes', G, 'if (!VpExeCheckSigsOn(build, base, kSigs, (int)(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))',
     'if (build == -5)', 'guard: not this EXE (0)'),
    ('guard-chain', G, '\tif (g_chained) g_chained();\n', '', 'guard: no look before'),
)


def test_mutants(s):
    for name, file, old, new, case in MUTANTS:
        src = (SRC / file).read_text(encoding='utf-8')
        pairs = [(old, new)] if isinstance(old, str) else list(zip(old, new))
        if not check('mutant %s: its line is in %s once' % (name, file), all(src.count(a) == 1 for a, _b in pairs), [src.count(a) for a, _b in pairs]):
            continue
        for a, b in pairs:
            src = src.replace(a, b)
        d = s / 'mutants' / name
        d.mkdir(parents=True, exist_ok=True)
        (d / file).write_text(src, encoding='utf-8', newline='\n')
        exe, ok, out = clang(s, d, [d / f if f == file else SRC / f for f in MINE], False)
        if not check('mutant %s: built' % name, ok, out[-2000:]):
            continue
        rc, text = run([exe], s / ('mutant_%s.out' % name), d)
        fails = [ln for ln in text.splitlines() if ln.startswith('FAIL')]
        check('mutant %s: the program goes red (exit %s; %s)' % (name, rc, next((ln[:150] for ln in fails if case in ln), 'NOT in its case')),
              rc != 0 and any(case in ln for ln in fails), text[-1500:])


def test_asan(s):
    env = rt.vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + INC + rt.exebuild_flags(s)
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          (EXE, FIXED + [SRC / f for f in MINE], flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\', '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True, errors='replace', timeout=120)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    run_unit(memcap + [d / EXE], 'asan', d, s / 'asan.out', env=env)


def test_gen(s, src):
    gen = REPO / 'proxy' / 'gen' / 'gen_runtime.py'
    entry = "RETURN_ADDRESS_HOOKS = ('ProxyHook_ICvPreGame2_setGameStarted',)"
    if not check('gen: the generator names the one hook', gen.read_text(encoding='utf-8').count(entry) == 1):
        return
    plain = s / 'gen_plain.py'   # the same generator without the entry, run from its own folder's place
    plain.write_text('import re, sys\np = %r\nt = open(p, encoding="utf-8").read().replace(%r, "RETURN_ADDRESS_HOOKS = ()")\n'
                     'sys.path.insert(0, %r)\nsys.argv[0] = p\nexec(compile(t, p, "exec"), {"__name__": "__main__", "__file__": p})\n'
                     % (str(gen), entry, str(gen.parent)), encoding='utf-8')
    for d, prog in (('gen-with', gen), ('gen-without', plain)):
        cp = subprocess.run([sys.executable, '-I', '-X', 'utf8', str(prog), '--out', str(s / d), '--hooks-proxy', str(SRC),
                             '--hooks-server', str(REPO / 'server' / 'src' / 'remote'), '--src', str(src)],
                            capture_output=True, text=True, errors='replace')
        if not check('gen: %s generated' % d, cp.returncode == 0, (cp.stdout + cp.stderr)[-1500:]):
            return
    changed = []
    names = sorted(str(p.relative_to(s / 'gen-with')) for p in (s / 'gen-with').rglob('*') if p.is_file())
    check('gen: the same files', names == sorted(str(p.relative_to(s / 'gen-without')) for p in (s / 'gen-without').rglob('*') if p.is_file()))
    for n in names:
        a, b = ((s / d / n).read_text(encoding='utf-8').splitlines() for d in ('gen-without', 'gen-with'))
        changed += [ln for ln in difflib.unified_diff(a, b, lineterm='', n=0) if ln[:1] in '+-' and ln[:3] not in ('+++', '---')]
    decl = 'void ProxyHook_ICvPreGame2_setGameStarted(Proxy_ICvPreGame2& self, bool vp_p0'
    call = '    ProxyHook_ICvPreGame2_setGameStarted(*this, vp_p0'
    check('gen: only the declaration and the one call differ', changed == ['-' + decl + ');', '+' + decl + ', const void* vp_returnsTo);',
                                                                           '-' + call + ');', '+' + call + ', __builtin_return_address(0));'],
          '\n'.join(changed))
    real = (s / 'gen-with' / 'proxy' / 'proxy_ifaces.gen.h').read_text(encoding='utf-8')
    fake = [ln for ln in (HERE / 'fake' / 'proxy_ifaces.gen.h').read_text(encoding='utf-8').splitlines() if ln.startswith('void Proxy')]
    check('gen: the stand-in header declares both functions as the generated one', len(fake) == 2 and all(real.count(ln) == 1 for ln in fake))


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--src', type=Path, help="the DLL's source at the lock's commit, for part 4")
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--no-mutants', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    try:
        test_proxy_toolchain(s)
        if a.no_mutants:
            print('note: the mutants NOT run (--no-mutants)')
        else:
            test_mutants(s)
        if a.no_asan:
            print('note: the ASan run NOT made (--no-asan)')
        else:
            test_asan(s)
        if a.src:
            test_gen(s, a.src.resolve())
        else:
            print('note: the generated files NOT compared (no --src)')
    finally:
        if 'd' in DESKS:
            DESKS['d'].close()
    bad = [n for n, ok in RESULTS if not ok]
    print('test_wall_release: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
