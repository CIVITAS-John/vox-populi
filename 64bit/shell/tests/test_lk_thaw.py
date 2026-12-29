"""Ticket 5931: a standstill between the composite's publish and the ring sink's GPU wait must not use up the deadline.

Cuts LkWritePublish and LkExactWait out of shell/composite/shell_composite.cpp and the CPU-sync wait of RingSink::end() out
of shell/frame/ring_sink.cpp, compiles them with ring_sink.cpp into shell/tests/lk_thaw_test.cpp (stand-in clock, no GPU, no window, no real sleep) and runs it, x64 and x86. No shell build needed.
By hand: python -I shell/tests/test_lk_thaw.py <outdir> [--asan] [--composite FILE] [--ring-sink FILE]
(older copies of the two files, for the failing-first runs; the ring_sink.cpp copy must lie in a shell/frame folder of its own
tree). Exit 0 = every case passed on both.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

SHELL = Path(__file__).resolve().parents[1]
VSDIR = os.environ.get("VSDIR") or r"C:\Program Files\Microsoft Visual Studio\2022\Community"


def between(src, start, end):
    """The one stretch of src from start up to end (without it)."""
    assert src.count(start) == 1, "%d times in shell_composite.cpp: %s" % (src.count(start), start)
    a = src.index(start)
    return src[a:src.index(end, a)]


def cut(composite):
    src = Path(composite).read_text(encoding="utf-8")
    publish = between(src, "// Writes the publish block (its seqlock)", "// A bounded wait: until ready() or the deadline.")
    wait = between(src, "template <class Pred> static int LkExactWait(", "\n}\n") + "\n}\n"
    return "// cut out of shell_composite.cpp by test_lk_thaw.py\n" + publish + wait


def cut_end(ring_sink):
    src = Path(ring_sink).read_text(encoding="utf-8")
    end = src[src.index("SinkStatus RingSink::end("):]
    return "// cut out of ring_sink.cpp by test_lk_thaw.py\n" + between(end, "\tif (m_sync == VPSYNC_CPU)\n", "\tif (deviceLost()) { abandon();")


def build_and_run(out, arch, asan=False, composite=None, ring_sink=None):
    """(exit code, output) of the test; a failed build is an assertion."""
    out = Path(out) / arch
    out.mkdir(parents=True, exist_ok=True)
    (out / "lk_thaw_cut.inc").write_text(cut(composite or SHELL / "composite" / "shell_composite.cpp"), encoding="utf-8")
    ring_sink = Path(ring_sink or SHELL / "frame" / "ring_sink.cpp").resolve()
    (out / "lk_thaw_end.inc").write_text(cut_end(ring_sink), encoding="utf-8")
    (out / "lk_thaw_sink.h").write_text('#define LK_THAW_RING_SINK "%s"\n' % ring_sink.as_posix(), encoding="utf-8")
    san = "/MD /fsanitize=address" if asan else "/MT"
    rt = r"Hostx64\x64\clang_rt.asan_dynamic-x86_64.dll" if arch == "x64" else r"Hostx86\x86\clang_rt.asan_dynamic-i386.dll"
    lines = [
        "@echo off",
        "set VSCMD_SKIP_SENDTELEMETRY=1",
        r'set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"',
        r'call "%s\VC\Auxiliary\Build\vcvarsall.bat" %s >nul || exit /b 1' % (VSDIR, arch),
        r'cl /nologo /Od /Zi %s /W4 /WX /EHsc /std:c++14 /DUNICODE /D_UNICODE /DNOMINMAX /FIlk_thaw_sink.h /I "%s" /I "%s\common" /I "%s\frame" '
        r'"%s\tests\lk_thaw_test.cpp" /Fo"%s\\" /Fd"%s\\" /Fe"%s\lk_thaw_test.exe" /link /DEBUG || exit /b 1'
        % (san, out, SHELL, SHELL, SHELL, out, out, out),
    ]
    if asan:
        lines.append(r'copy /y "%%VCToolsInstallDir%%bin\%s" "%s\" >nul || exit /b 1' % (rt, out))
    (out / "build.cmd").write_text("\n".join(lines) + "\n", encoding="ascii")
    kw = dict(stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
    b = subprocess.run(["cmd.exe", "/c", str(out / "build.cmd")], timeout=300, **kw)
    assert b.returncode == 0, b.stdout
    r = subprocess.run([str(out / "lk_thaw_test.exe")], timeout=300, **kw)
    return r.returncode, r.stdout


def _check(tmp_path, arch):
    rc, text = build_and_run(tmp_path, arch)
    assert rc == 0 and "0 case(s) failed" in text, text


def test_lk_thaw_x64(tmp_path):
    _check(tmp_path, "x64")


def test_lk_thaw_x86(tmp_path):
    _check(tmp_path, "x86")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outdir")
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--composite", help="cut the composite's code out of this file instead")
    ap.add_argument("--ring-sink", help="this ring_sink.cpp instead")
    a = ap.parse_args()
    worst = 0
    for arch_ in ("x64", "x86"):
        code, output = build_and_run(Path(a.outdir).resolve(), arch_, a.asan, a.composite, a.ring_sink)
        print("[%s]\n%s[%s] exit %d" % (arch_, output, arch_, code))
        worst = worst or code
    sys.exit(1 if worst else 0)
