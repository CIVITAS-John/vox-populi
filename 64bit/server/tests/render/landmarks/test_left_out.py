"""Ticket 5862 (D377): a model file the server leaves out because one of its textures does not load is named once, LOUD,
with the texture; the count of prepare failures is as before.

Builds left_out_test.exe (left_out_test.cpp + render/src/common/status.cpp; the product's step is the header
server/src/render/landmarks/srv_model_left_out.h, which srv_model_layer_c5r.cpp's prepare loop calls) with the server's
toolchain (clang-cl x64 /std:c++14 /W3 /WX, tools/x64-dll/build.py's vcvars), through the launch gate, into a temporary
folder, then runs each case. A case passes when its line says PASS and the exit code is 0; the negative of the runner
(selftest_fail) must fail with exit 1. No game, no install, no device. About 10 s.

    set PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
    python -I -m pytest server/tests/render/landmarks/test_left_out.py -q -p no:cacheprovider
"""
import importlib.util
import subprocess
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
NOWIN = 0x08000000
SRC = [HERE / "left_out_test.cpp", REPO / "render" / "src" / "common" / "status.cpp"]
INCLUDES = [REPO / "server" / "src" / "render", REPO / "render" / "include"]


@pytest.fixture(scope="module")
def exe(tmp_path_factory):
    sys.path.insert(0, str(REPO / "perf" / "quietlock"))
    import gate
    gate.require("ticket 5862 left_out_test build (server/tests/render/landmarks/test_left_out.py)")
    spec = importlib.util.spec_from_file_location("x64build", REPO / "tools" / "x64-dll" / "build.py")
    x64build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(x64build)
    out = tmp_path_factory.mktemp("left_out")
    env = x64build.load_vcvars_env(lambda m, echo=True: None, out / "vcvars-env.json")
    env = dict(env, VSCMD_SKIP_SENDTELEMETRY="1")
    exe = out / "left_out_test.exe"
    cmd = [str(x64build.CLANG_CL), "-m64", "/nologo", "/MD", "/EHsc", "/std:c++14", "/W3", "/WX", "/O2",
           "-fuse-ld=lld", "/D_CRT_SECURE_NO_WARNINGS"] + [f"/I{p}" for p in INCLUDES] + \
        [f"/Fe{exe}", f"/Fo{out}\\"] + [str(s) for s in SRC]
    cp = subprocess.run(cmd, capture_output=True, text=True, errors="replace", env=env, cwd=str(out), creationflags=NOWIN)
    assert cp.returncode == 0 and exe.exists(), cp.stdout[-3000:] + cp.stderr[-3000:]
    return exe


def run(exe, case):
    p = subprocess.run([str(exe), case], capture_output=True, text=True, timeout=60, creationflags=NOWIN)
    return p.returncode, p.stdout + p.stderr


@pytest.mark.parametrize("case", ["one_bad_texture", "broken_install"])
def test_case(exe, case):
    rc, out = run(exe, case)
    print(out)
    assert rc == 0 and ("CASE %s PASS" % case) in out and "FAIL line" not in out, out


def test_a_failing_check_fails_the_case(exe):
    rc, out = run(exe, "selftest_fail")
    assert rc == 1 and "CASE selftest_fail FAIL" in out and "FAIL line" in out, out


def test_unknown_case(exe):
    rc, out = run(exe, "no_such_case")
    assert rc == 2 and "unknown case" in out, out
