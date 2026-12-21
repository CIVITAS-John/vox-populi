"""Test of what the server sends to the EXE when the active player changes (server/src/remote/srv_active_team.h; ticket
5762, fork #112, 2026-12-18), on stand-in DLL objects: no game, no DLL, about 20 s.

    python -I perf/quietlock/quietlock.py run --who 5762 --what "active team test" -- \
        python -I server/tests/remote/run_active_team_test.py --out DIR [--src FORK_TREE | --fork CLONE]

1. Stand-ins of ICvGameContext1, ICvGame1 and ICvTeam1 (server/tests/feed/gen_standins.py) into DIR/standins.gen.h.
2. clang-cl x64 with the server's flags builds test_active_team.cpp and runs it: every check passes (exit 0, "0 failed").
3. Negative: the same checks with -DACTIVE_TEAM_OLD, the behaviour before the ticket (the call forwarded alone), must exit 1,
   with a failure in every case that expects bridges and in no other.
4. The wiring, by text: srv_remote_objects.cpp overrides PublishActivePlayer through ForwardActivePlayer.
--src: a fork tree (default: the include folders at deps/dll.lock's commit by `git archive` from --fork, default
tools/x64-dll/build.py DEFAULT_SRC, into DIR/src). Exit 0 all passed, 1 a failure, 2 a set-up or build step failed.
"""
import argparse
import importlib.util
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
NOWIN = 0x08000000
BRIDGE_CASES = {'with-technology', 'style-of-the-era', 'observer-and-back', 'first-player-of-a-game', 'flag-already-set',
                'lock-held-elsewhere'}


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--src', type=Path, default=None)
    ap.add_argument('--fork', type=Path, default=None)
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('the active team test (server/tests/remote/run_active_team_test.py)', None)
    except ImportError:
        print('run_active_team_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    x64build = load('x64build', REPO / 'tools' / 'x64-dll' / 'build.py')
    src = a.src
    standins = load('gen_standins', REPO / 'server' / 'tests' / 'feed' / 'gen_standins.py')
    standins.CLASSES = ['ICvGameContext1', 'ICvGame1', 'ICvTeam1']
    try:
        if not src:
            dbtest = load('run_db_write_test', REPO / 'server' / 'tests' / 'db' / 'run_db_write_test.py')
            dirs = [d.replace('\\', '/') for d in x64build.INCLUDE_DIRS if d != 'CvGameCoreDLL_Expansion2']
            dbtest.extract_src(a.fork or x64build.DEFAULT_SRC, x64build.read_dll_lock()['commit'], dirs, out / 'src')
            src = out / 'src'
        (out / 'standins.gen.h').write_text(standins.generate(src), encoding='utf-8')
    except (OSError, ValueError, RuntimeError, KeyError) as e:
        print(f'run_active_team_test: set-up: {e} (pass --src, or --fork with a clone that holds the pinned commit)')
        return 2
    defs = [f'/D{d}' for d in x64build.PREDEFS['debug'] if d not in ('_USRDLL', '_WINDLL', 'CVGAMECOREDLL_EXPORTS',
                                                                      'VPDEBUG')]
    defs += ['/D_SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING']
    incs = [f'/I{p}' for p in (out, REPO / 'server' / 'src', REPO / 'server' / 'src' / 'remote', REPO / 'ipc' / 'include',
                               REPO / 'proxy' / 'include')]
    ext = [f'/external:I{src / d}' for d in x64build.INCLUDE_DIRS]
    env = x64build.load_vcvars_env(lambda m, echo=True: None, out / 'vcvars-env.json')

    # Vox Deorum: use the shared warning flags, which drop groups Clang 20 removed.
    def build_run(name, extra):
        exe = out / f'{name}.exe'
        exe.unlink(missing_ok=True)
        cmd = [str(x64build.CLANG_CL), '-m64', '-msse3', '/nologo', '/MD', '/EHsc', '/fp:precise', '/Zc:wchar_t',
               '/std:c++14', '/W3', '/WX', '/O2', '/Zi', '-fuse-ld=lld'] + defs + extra + incs + ['/external:W0'] + ext + \
              x64build.warning_flags() + \
              ['-Wno-deprecated-declarations', '-Wno-microsoft-include', '-Wno-pragma-pack', '-Wno-unused-value',
               '-Wno-overloaded-virtual', '-Wno-invalid-offsetof', f'/Fe{exe}', f'/Fo{out / name}.obj',
               str(HERE / 'test_active_team.cpp'), '/link', 'kernel32.lib']
        cp = subprocess.run(cmd, capture_output=True, text=True, errors='replace', creationflags=NOWIN, env=env, cwd=str(out))
        if cp.returncode or not exe.exists():
            print((cp.stdout + cp.stderr).rstrip()[-6000:])
            print(f'run_active_team_test: BUILD FAILED ({name})')
            return None
        cp = subprocess.run([str(exe)], capture_output=True, text=True, errors='replace', creationflags=NOWIN, cwd=str(out),
                            timeout=60)
        print(cp.stdout.rstrip())
        return cp

    now = build_run('test_active_team', [])
    old = build_run('test_active_team_old', ['/DACTIVE_TEAM_OLD'])
    if now is None or old is None:
        return 2
    ok = now.returncode == 0 and ' 0 failed' in now.stdout and 'FAIL' not in now.stdout
    failed = set(re.findall(r'^FAIL ([\w-]+):', old.stdout, re.M))
    neg = old.returncode == 1 and failed == BRIDGE_CASES
    text = (REPO / 'server' / 'src' / 'remote' / 'srv_remote_objects.cpp').read_text(encoding='utf-8')
    wired = re.search(r'void PublishActivePlayer\(PlayerTypes ePlayer, PlayerTypes eOldPlayer\) override\s*\{\s*'
                      r'SrvRemote::ForwardActivePlayer\(SrvRemote::Context\(\), ePlayer, eOldPlayer, t_bSuppressLock,', text)
    for name, good in (('the new behaviour', ok), (f'negative: the old behaviour fails {sorted(failed)}', neg),
                       ('the override in srv_remote_objects.cpp', bool(wired))):
        print(f'run_active_team_test: {name}: {"PASS" if good else "FAIL"}')
    return 0 if ok and neg and wired else 1


if __name__ == '__main__':
    sys.exit(main())
