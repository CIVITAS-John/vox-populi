"""Ticket 5829: `--release-mark NAME` of tools/x64-dll/build.py and build_all.py: the VP64 release's name in the DLL's version string.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/x64-dll/tests/test_release_mark.py -q -p no:cacheprovider

Offline, no compile: the name check, the version string (after "+m43"; unchanged without a mark), the length the DLL's dump name
has room for, the smoke log's check of both tokens, and the refusals of both scripts from the command line.
"""
from __future__ import annotations

import importlib.util
import json
import subprocess
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
X64 = HERE.parent


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


b = _load("x64build_5829", X64 / "build.py")
sys.modules.setdefault("build", b)   # build_all.py does `import build as x64build`
sys.path.insert(0, str(X64))
ba = _load("x64buildall_5829", X64 / "build_all.py")
INFO = {"describe": "Release-5.5-193-gb44ba16e55", "mode": "copy", "dirty": False}
LONG = "x" * 24


# ---- the name --------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize("name", ["0.1b9h1", "0.1b10", "beta-10_rc.2", "m", "m43a", "v0.1", LONG])
def test_names_that_pass(name):
    assert b.check_release_mark(name) == name


def test_no_name_is_no_mark():
    assert b.check_release_mark(None) == ""


@pytest.mark.parametrize("name, why", [
    ("0.1 b9", "letters, digits"), ("0.1+b9", "letters, digits"), ('0.1"b9', "letters, digits"), ("0.1\\n", "letters, digits"),
    ("0.1b9\n", "letters, digits"), ("0.1/b9", "letters, digits"), ("\u0663.1", "letters, digits"), ("b\u00eata", "letters, digits"), ("%s%n", "letters, digits"), ("", "letters, digits"),
    (".1b9", "letters, digits"), ("-b9", "letters, digits"), ("x" * 25, "24 characters"),
    ("m43", "major-civilisation count"), ("M22", "major-civilisation count"), ("m1234", "major-civilisation count")])
def test_names_that_are_refused(name, why):
    with pytest.raises(b.ReleaseMarkError, match=why):
        b.check_release_mark(name)


# ---- the string ------------------------------------------------------------------------------------------------------
def test_version_string_with_and_without_the_mark():
    assert b.version_string(INFO) == "Release-5.5-193-gb44ba16e55 Copy"
    assert b.version_string(INFO, "", "") == "Release-5.5-193-gb44ba16e55 Copy"
    assert b.version_string(INFO, "", "0.1b10") == "Release-5.5-193-gb44ba16e55+vp64-0.1b10 Copy"
    assert b.version_string(INFO, "m43", "0.1b10") == "Release-5.5-193-gb44ba16e55+m43+vp64-0.1b10 Copy"
    assert b.version_string({**INFO, "mode": "git"}, "", "0.1b10") == "Release-5.5-193-gb44ba16e55+vp64-0.1b10 Clean"


def test_longest_name_fits_the_dump_name():
    """CvGlobals.cpp copies the part between the first '-' and the last ' ' into char shortVersion[64] (strncpy_s)."""
    v = b.version_string({**INFO, "describe": "Release-5.5.1-1234-gb44ba16e55"}, "m43", LONG)
    assert len(v[v.index("-") + 1:v.rindex(" ")]) < b.VERSION_SHORT_MAX == 64


def test_a_string_too_long_for_the_dump_name_is_refused_only_with_a_mark():
    long = {**INFO, "describe": "Release-" + "9" * 60}
    assert b.version_string(long) == "Release-" + "9" * 60 + " Copy"   # as before: not this option's business
    with pytest.raises(b.ReleaseMarkError, match="64"):
        b.version_string(long, "", "0.1b10")


def test_commit_overlay_writes_the_mark(tmp_path):
    info = {**INFO, "src": tmp_path / "s"}
    b.write_commit_overlay(tmp_path / "o", info, "m43", "0.1b10")
    assert '"Release-5.5-193-gb44ba16e55+m43+vp64-0.1b10 Copy"' in (tmp_path / "o/gen/commit_id.inc").read_text(encoding="utf-8")


# ---- build_all's smoke check -----------------------------------------------------------------------------------------
def seen(n, version):
    return {"major_civs": n, "version": version, "log": "x"}


V = "Release-5.5-193-gb44ba16e55"


@pytest.mark.parametrize("n, version, mark", [
    (22, f"{V} Copy", ""), (43, f"{V}+m43 Copy", ""), (22, f"{V}+vp64-0.1b10 Copy", "0.1b10"), (43, f"{V}+m43+vp64-0.1b10 Copy", "0.1b10"),
    (22, f"{V}+vp64-a-m43 Copy", "a-m43")])
def test_smoke_takes_the_tokens_asked_for(n, version, mark):
    assert ba.smoke_major_problem(seen(n, version), n, mark) is None


@pytest.mark.parametrize("n, version, mark, why", [
    (22, f"{V} Copy", "0.1b10", 'does not carry "\\+vp64-0.1b10"'),
    (22, f"{V}+vp64-0.1b1 Copy", "0.1b10", 'does not carry "\\+vp64-0.1b10"'),
    (22, f"{V}+vp64-0.1b101 Copy", "0.1b10", 'does not carry "\\+vp64-0.1b10"'),
    (22, f"{V}+vp64-0.1b10 Copy", "", "carries a release mark"),
    (43, f"{V}+vp64-0.1b10 Copy", "0.1b10", 'does not carry "\\+m43"'),
    (22, f"{V}+m43+vp64-0.1b10 Copy", "0.1b10", "carries a major-count tag")])
def test_smoke_refuses_other_tokens(n, version, mark, why):
    import re
    assert re.search(why, ba.smoke_major_problem(seen(n, version), n, mark) or "no problem")


# ---- the command lines: refusals before anything is written ------------------------------------------------------------
def git_tree(tmp_path):
    src = tmp_path / "src"
    (src / "CvGameCoreDLLUtil/include").mkdir(parents=True)
    (src / b.MAJOR_CIVS_HEADER).write_text("// none\n", encoding="utf-8")
    (src / "build_vp_clang.py").write_text("CPP = [\n]\n", encoding="utf-8")
    (src / "CvGameCoreDLL_Expansion2").mkdir()
    for args in (["init", "-q"], ["config", "user.email", "t@example.invalid"], ["config", "user.name", "t"], ["add", "-A"],
                 ["commit", "-q", "-m", "t"]):
        subprocess.run(["git", "-C", str(src)] + args, check=True, capture_output=True)
    return src


def run(script, src, out, *extra):
    cp = subprocess.run([sys.executable, "-I", str(X64 / script), "--src", str(src), "--unlocked", "--out", str(out)] + list(extra),
                        capture_output=True, text=True)
    return cp.returncode, cp.stdout + cp.stderr


@pytest.mark.parametrize("script, lead", [("build.py", "build.py: FAILED: "), ("build_all.py", "build_all: FAILED at step src (exit 1): ")])
@pytest.mark.parametrize("name", ["a b", "m43", "x" * 25, ""])
def test_cli_refuses_a_wrong_name_and_writes_nothing(tmp_path, script, lead, name):
    rc, text = run(script, git_tree(tmp_path), tmp_path / "out", "--release-mark", name)
    assert rc != 0 and f"{lead}--release-mark " in text, text[-600:]
    assert not (tmp_path / "out").exists()


def test_cli_refuses_the_mark_with_the_sources_own_commit_id(tmp_path):
    rc, text = run("build.py", git_tree(tmp_path), tmp_path / "out", "--release-mark", "0.1b10", "--no-commit-id")
    assert rc != 0 and "--release-mark and --no-commit-id" in text
    assert not (tmp_path / "out").exists()


@pytest.mark.parametrize("old, new", [("0.1b9", "0.1b10"), (None, "0.1b10"), ("0.1b9", None)])
def test_link_only_refuses_objects_of_another_mark(tmp_path, old, new):
    out = tmp_path / "out"
    out.mkdir()
    (out / "build-summary.json").write_text(json.dumps({"config": "debug", "major_civs": 22, **({"release_mark": old} if old else {})}), encoding="utf-8")
    rc, text = run("build.py", git_tree(tmp_path), out, "--link-only", *(["--release-mark", new] if new else []))
    assert rc != 0 and "built with another --release-mark" in text


def test_build_all_hands_the_mark_to_the_dll_step_only():
    """The option reaches build.py's command line only when given, so a build without it runs the command it ran before."""
    assert ba.release_mark_args("") == []
    assert ba.release_mark_args("0.1b10") == ["--release-mark", "0.1b10"]
