"""Ticket 5870: host test of the live-terrain map seed's reader and report (server/src/srv_liveterrain_seed.cpp, ticket 4912);
no game, no DLL, about 10 s.

    python -I perf/quietlock/quietlock.py run --who <t> --what "seed report test" -- \
        python -I server/tests/liveterrain_seed/run_liveterrain_seed_test.py --out DIR [--src FORK_TREE | --fork CLONE]

clang-cl x64 with the server's flags builds test_liveterrain_seed.cpp with the product file and runs it. The product file
includes the DLL fork's interface headers: --src names a fork tree (default: the include folders at deps/dll.lock's commit by
`git archive` from --fork, default tools/x64-dll/build.py DEFAULT_SRC, into DIR/src). clang-cl only: those headers do not
compile with MSVC, so there is no ASan build. Exit 0 all passed, 1 a check failed, 2 a set-up or build step failed.
Pattern: server/tests/remote/run_active_team_test.py.
"""
import argparse
import importlib.util
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
NOWIN = 0x08000000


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
        gate.require('the live terrain seed test (server/tests/liveterrain_seed/run_liveterrain_seed_test.py)', None)
    except ImportError:
        print('run_liveterrain_seed_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    x64build = load('x64build', REPO / 'tools' / 'x64-dll' / 'build.py')
    src = a.src
    if not src:
        try:
            dbtest = load('run_db_write_test', REPO / 'server' / 'tests' / 'db' / 'run_db_write_test.py')
            dirs = [d.replace('\\', '/') for d in x64build.INCLUDE_DIRS if d != 'CvGameCoreDLL_Expansion2']
            dbtest.extract_src(a.fork or x64build.DEFAULT_SRC, x64build.read_dll_lock()['commit'], dirs, out / 'src')
            src = out / 'src'
        except (OSError, ValueError, RuntimeError, KeyError) as e:
            print(f'run_liveterrain_seed_test: set-up: {e} (pass --src, or --fork with a clone that holds the pinned commit)')
            return 2
    exe = out / 'test_liveterrain_seed.exe'
    exe.unlink(missing_ok=True)
    cmd = [str(x64build.CLANG_CL), '-m64', '-msse3', '/nologo', '/MD', '/EHsc', '/fp:precise', '/Zc:wchar_t', '/std:c++14',
           '/W3', '/WX', '/O2', '/Zi', '-fuse-ld=lld', '/D_SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING']
    cmd += [f'/D{d}' for d in x64build.PREDEFS['debug'] if d not in ('_USRDLL', '_WINDLL', 'CVGAMECOREDLL_EXPORTS', 'VPDEBUG')]
    cmd += [f'/I{REPO / "server" / "src"}', '/external:W0'] + [f'/external:I{src / d}' for d in x64build.INCLUDE_DIRS]
    cmd += [f'-Wno-{w}' for w in x64build.CL_SUPPRESS]
    cmd += ['-Wno-deprecated-declarations', '-Wno-microsoft-include', '-Wno-pragma-pack', '-Wno-unused-value',
            '-Wno-overloaded-virtual', '-Wno-invalid-offsetof', f'/Fe{exe}', f'/Fo{out}\\',
            str(HERE / 'test_liveterrain_seed.cpp'), str(REPO / 'server' / 'src' / 'srv_liveterrain_seed.cpp'),
            '/link', 'kernel32.lib']
    env = x64build.load_vcvars_env(lambda m, echo=True: None, out / 'vcvars-env.json')
    cp = subprocess.run(cmd, capture_output=True, text=True, errors='replace', creationflags=NOWIN, env=env, cwd=str(out))
    if cp.returncode or not exe.exists():
        print((cp.stdout + cp.stderr).rstrip()[-6000:])
        print('run_liveterrain_seed_test: BUILD FAILED')
        return 2
    cp = subprocess.run([str(exe)], capture_output=True, text=True, errors='replace', creationflags=NOWIN, cwd=str(out),
                        timeout=60)
    print(cp.stdout.rstrip())
    ok = cp.returncode == 0 and ' 0 failed' in cp.stdout and 'FAIL' not in cp.stdout
    print(f'run_liveterrain_seed_test: clang-cl x64: {"PASS" if ok else "FAIL"}')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
