"""Ticket 0574 (MC #6806/#6824/#6827, with lead-0504): tools/x64-dll/build.py's marker defines. A DLL source that carries
a product feature's marker header in CvGameCoreDLL_Expansion2 gets that feature's defines on the compile line, in
MARKER_DEFINES order (hidden embarks, then 0504's danger package); a source without markers keeps its compile line
byte for byte; VP64_MARKER_DEFINES=0 turns every marker define off; build-summary.json names them; the speed kit's
define-off and as-pin builds always build with the opt-out.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -m pytest tools/x64-dll/tests/test_marker_defines.py -q
"""
from __future__ import annotations

import ast
import importlib.util
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
X64 = HERE.parent
REPO = X64.parent.parent
# Ticket 0857: the exported 64bit/ folder (no tracker/) carries no perf/speedkit/ (the project's own build kits); there
# the tests of its scripts skip, naming it. In this repository a missing file still fails (COMMON rule 9).
needs_speedkit = pytest.mark.skipif(not (REPO / "tracker").is_dir() and not (REPO / "perf" / "speedkit").is_dir(),
                                    reason="an export: perf/speedkit/ (the project's build kits) is not exported")


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


b = _load("x64build_0574", X64 / "build.py")
HE = "/DVP64_HIDDEN_EMBARK"
DANGER = ["/DVP64_SPEED_DANGER", "/DVP64_SPEED_DANGER_DG7"]


def source(tmp_path, *markers):
    src = tmp_path / "src"
    (src / "CvGameCoreDLL_Expansion2").mkdir(parents=True)
    for m in markers:
        (src / "CvGameCoreDLL_Expansion2" / m).write_text("#pragma once\n", encoding="ascii")
    return src


@pytest.fixture(autouse=True)
def no_opt_out(monkeypatch):
    monkeypatch.delenv(b.MARKER_OPT_OUT_ENV, raising=False)


@pytest.mark.parametrize("config", ["release", "debug", "fast"])
@pytest.mark.parametrize("major", [None, "/DMOD_GLOBAL_MAX_MAJOR_CIVS=43"])
def test_each_marker_both_and_none(tmp_path, config, major):
    cases = {("VP64HiddenEmbark.h",): [HE], ("VP64SpeedDanger.h",): DANGER,
             ("VP64SpeedDanger.h", "VP64HiddenEmbark.h"): [HE] + DANGER}
    for i, (markers, want) in enumerate(cases.items()):
        src = source(tmp_path / str(i))
        plain = b.cl_args(src, config, True, None, major)   # the same folder without markers (paths are in the line)
        assert not any(d in plain for d in [HE] + DANGER)
        for m in markers:
            (src / "CvGameCoreDLL_Expansion2" / m).write_text("#pragma once\n", encoding="ascii")
        got = b.cl_args(src, config, True, None, major)
        at = got.index(want[0])
        assert got[at:at + len(want)] == want                            # in that order, together
        assert got[:at] + got[at + len(want):] == plain                  # nothing else changes
        before = major if major else "/D" + b.PREDEFS[config][-1]
        assert got[at - 1] == before and got[at + len(want)].startswith("/I")


def test_no_marker_line_is_byte_for_byte_the_old_one(tmp_path):
    # the line of a pin source: as before 0573 (no marker define anywhere)
    src = source(tmp_path)
    got = b.cl_args(src, "release", True, None, None)
    assert [a for a in got if "VP64_" in a] == []
    assert b.marker_defines(src) == []


def test_the_opt_out(tmp_path, monkeypatch):
    src = source(tmp_path)
    plain = b.cl_args(src, "release", True)
    for m in ("VP64HiddenEmbark.h", "VP64SpeedDanger.h"):
        (src / "CvGameCoreDLL_Expansion2" / m).write_text("#pragma once\n", encoding="ascii")
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.cl_args(src, "release", True) == plain
    rec = b.marker_record(src)
    assert rec == {"marker_defines": [], "markers_found": ["VP64HiddenEmbark.h", "VP64SpeedDanger.h"],
                   "marker_defines_opt_out": True}
    for other in ("1", "", "no", "00"):                                  # only exactly 0 opts out
        monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, other)
        assert b.marker_defines(src) == ["VP64_HIDDEN_EMBARK", "VP64_SPEED_DANGER", "VP64_SPEED_DANGER_DG7"]


def test_the_summary_record(tmp_path):
    assert b.marker_record(source(tmp_path / "a")) == {"marker_defines": [], "markers_found": [],
                                                       "marker_defines_opt_out": False}
    assert b.marker_record(source(tmp_path / "b", "VP64SpeedDanger.h")) == {
        "marker_defines": ["VP64_SPEED_DANGER", "VP64_SPEED_DANGER_DG7"], "markers_found": ["VP64SpeedDanger.h"],
        "marker_defines_opt_out": False}


def test_the_speed_packages_of_0960(tmp_path):
    # ticket 0960: the small heap (5181), policy (0964) and missionary (0965/0976) packages go on with their marker
    # headers, after the earlier markers and in MARKER_DEFINES order; a pin source with every marker gets all of them
    allm = ("VP64HiddenEmbark.h", "VP64SpeedDanger.h", "VP64DeferAIDiplomacy.h", "VP64SpeedSmallHeap.h",
            "VP64SpeedPolicy.h", "VP64SpeedMissionary.h")
    assert b.marker_defines(source(tmp_path / "s", "VP64SpeedSmallHeap.h")) == ["VP64_SPEED_SMALLHEAP"]
    # (since 5381 the policy row also gives VP64_SPEED_PO1, which lives in the policy package's files)
    assert b.marker_defines(source(tmp_path / "p", "VP64SpeedPolicy.h")) == ["VP64_SPEED_POLICY", "VP64_SPEED_PO1"]
    assert b.marker_defines(source(tmp_path / "m", "VP64SpeedMissionary.h")) == ["VP64_SPEED_MISSIONARY"]
    assert b.marker_defines(source(tmp_path / "a", *reversed(allm))) == [
        "VP64_HIDDEN_EMBARK", "VP64_SPEED_DANGER", "VP64_SPEED_DANGER_DG7", "VP64_DEFER_AI_DIPLOMACY",
        "VP64_SPEED_SMALLHEAP", "VP64_SPEED_POLICY", "VP64_SPEED_PO1", "VP64_SPEED_MISSIONARY"]
    # the line of a source with the first three markers only (today's pin d351d20b3) is unchanged by the new rows
    old = source(tmp_path / "o", *allm[:3])
    got = b.cl_args(old, "release", True, None, None)
    assert "/DVP64_SPEED_POLICY" not in got and "/DVP64_SPEED_MISSIONARY" not in got


TRADE = ["VP64_SPEED_TRADE", "VP64_SPEED_TRADE_TR4", "VP64_SPEED_TRADE_TR7", "VP64_SPEED_TRADE_TR8"]


def test_the_speed_packages_of_5277(tmp_path, monkeypatch):
    # ticket 5277: epic 0562's trade (5320) and P4 (5323) packages go on with their marker headers, after the
    # missionary line and in MARKER_DEFINES order; a source with every marker gets all twelve; the source of the pin
    # before 5277 (bc9f5dde3: the six markers of 0960) keeps its compile line; the opt-out turns them off too
    old6 = ("VP64HiddenEmbark.h", "VP64SpeedDanger.h", "VP64DeferAIDiplomacy.h", "VP64SpeedSmallHeap.h",
            "VP64SpeedPolicy.h", "VP64SpeedMissionary.h")
    assert b.marker_defines(source(tmp_path / "t", "VP64SpeedTrade.h")) == TRADE
    assert b.marker_defines(source(tmp_path / "4", "VP64SpeedP4.h")) == ["VP64_SPEED_P4"]
    allm = old6 + ("VP64SpeedTrade.h", "VP64SpeedP4.h")
    assert b.marker_defines(source(tmp_path / "a", *reversed(allm))) == [
        "VP64_HIDDEN_EMBARK", "VP64_SPEED_DANGER", "VP64_SPEED_DANGER_DG7", "VP64_DEFER_AI_DIPLOMACY",
        "VP64_SPEED_SMALLHEAP", "VP64_SPEED_POLICY", "VP64_SPEED_PO1", "VP64_SPEED_MISSIONARY"] + TRADE + [
        "VP64_SPEED_P4"]
    got = b.cl_args(source(tmp_path / "a2", *allm), "release", True, None, None)
    at = got.index("/DVP64_SPEED_MISSIONARY")
    assert got[at + 1:at + 6] == ["/D" + d for d in TRADE + ["VP64_SPEED_P4"]]
    old = source(tmp_path / "o", *old6)
    got = b.cl_args(old, "release", True, None, None)
    assert not any(a.startswith("/DVP64_SPEED_TRADE") or a == "/DVP64_SPEED_P4" for a in got)
    full = source(tmp_path / "f", *allm)
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.marker_defines(full) == []
    assert [a for a in b.cl_args(full, "release", True, None, None) if "VP64_" in a] == []


P5381 = ["VP64_SPEED_P3", "VP64_SPEED_P5", "VP64_SPEED_P6", "VP64_SPEED_P7", "VP64_SPEED_P11"]


def test_the_speed_packages_of_5381(tmp_path, monkeypatch):
    # ticket 5381 (beta 8's pin batch): epic 0562's P3, P5, P6, P7 and P11 go on with their marker headers after P4,
    # in that order; PO1 rides the policy row (its code is in the policy package's files); P3's TA17 stays off;
    # the source of 5277's pin b2690b0e1 (eight markers) gains only PO1 (no PO1 code there) and none of the five;
    # the opt-out turns them off too
    old8 = ("VP64HiddenEmbark.h", "VP64SpeedDanger.h", "VP64DeferAIDiplomacy.h", "VP64SpeedSmallHeap.h",
            "VP64SpeedPolicy.h", "VP64SpeedMissionary.h", "VP64SpeedTrade.h", "VP64SpeedP4.h")
    new5 = ("VP64SpeedP3.h", "VP64SpeedP5.h", "VP64SpeedP6.h", "VP64SpeedP7.h", "VP64SpeedP11.h")
    for h, d in zip(new5, P5381):
        assert b.marker_defines(source(tmp_path / h, h)) == [d]
    allm = old8 + new5
    want = ["VP64_HIDDEN_EMBARK", "VP64_SPEED_DANGER", "VP64_SPEED_DANGER_DG7", "VP64_DEFER_AI_DIPLOMACY",
            "VP64_SPEED_SMALLHEAP", "VP64_SPEED_POLICY", "VP64_SPEED_PO1", "VP64_SPEED_MISSIONARY"] + TRADE + [
            "VP64_SPEED_P4"] + P5381
    assert b.marker_defines(source(tmp_path / "a", *reversed(allm))) == want
    got = b.cl_args(source(tmp_path / "a2", *allm), "release", True, None, None)
    at = got.index("/DVP64_SPEED_P4")
    assert got[at + 1:at + 6] == ["/D" + d for d in P5381]
    old = b.cl_args(source(tmp_path / "o", *old8), "release", True, None, None)
    assert not any(a in old for a in ["/D" + d for d in P5381])
    assert not any("TA11" in d or "TA17" in d for _, ds in b.MARKER_DEFINES for d in ds)
    full = source(tmp_path / "f", *allm)
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.marker_defines(full) == []
    assert [a for a in b.cl_args(full, "release", True, None, None) if "VP64_" in a] == []


def test_p14_row(tmp_path, monkeypatch):
    # ticket 5326's P14 (beta 8's pin 434786df9, default on, MC #36693): its marker header turns VP64_SPEED_P14 on,
    # after P11; a source without the header does not get it; the opt-out turns it off too
    assert b.marker_defines(source(tmp_path / "h", "VP64SpeedP14.h")) == ["VP64_SPEED_P14"]
    got = b.cl_args(source(tmp_path / "a", "VP64SpeedP11.h", "VP64SpeedP14.h"), "release", True, None, None)
    assert got.index("/DVP64_SPEED_P14") == got.index("/DVP64_SPEED_P11") + 1
    old = b.cl_args(source(tmp_path / "o", "VP64SpeedP11.h"), "release", True, None, None)
    assert "/DVP64_SPEED_P14" not in old
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.marker_defines(source(tmp_path / "f", "VP64SpeedP14.h")) == []


def test_openlist_row(tmp_path, monkeypatch):
    # ticket 5423 (beta 9's pin batch): 5329's open list goes on with its marker header (added in the fork by the pin
    # batch), after P14; a source without the header (beta 8's pin) does not get it; the opt-out turns it off too
    assert b.marker_defines(source(tmp_path / "h", "VP64SpeedOpenList.h")) == ["VP64_SPEED_OPENLIST"]
    got = b.cl_args(source(tmp_path / "a", "VP64SpeedP14.h", "VP64SpeedOpenList.h"), "release", True, None, None)
    assert got.index("/DVP64_SPEED_OPENLIST") == got.index("/DVP64_SPEED_P14") + 1
    old = b.cl_args(source(tmp_path / "o", "VP64SpeedP14.h"), "release", True, None, None)
    assert "/DVP64_SPEED_OPENLIST" not in old
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.marker_defines(source(tmp_path / "f", "VP64SpeedOpenList.h")) == []


def test_markers_elsewhere_do_not_count(tmp_path):
    src = source(tmp_path)
    (src / "VP64SpeedDanger.h").write_text("x", encoding="ascii")
    (src / "CvGameCoreDLL_Expansion2" / "VP64SpeedDanger.h.txt").write_text("x", encoding="ascii")
    assert b.marker_defines(src) == []


def test_never_in_predefs_and_never_the_verify_defines():
    for cfg, defs in b.PREDEFS.items():
        assert not any(d.startswith("VP64_") for d in defs), cfg
    given = [d for _, ds in b.MARKER_DEFINES for d in ds]
    assert not any(x in d for d in given for x in ("_VERIFY", "_STATS", "_SPOIL"))


@needs_speedkit
def test_defineoff_builds_with_the_opt_out():
    tree = ast.parse((REPO / "perf" / "speedkit" / "defineoff.py").read_text(encoding="utf-8"))
    envs = [n for n in ast.walk(tree) if isinstance(n, ast.Call) and getattr(n.func, "id", "") == "dict"
            and n.args and ast.unparse(n.args[0]) == "os.environ"]
    assert envs, "defineoff.py builds no env from os.environ"
    for n in envs:
        kw = {k.arg: ast.unparse(k.value) for k in n.keywords}
        assert kw.get("VP64_MARKER_DEFINES") == "'0'", ast.unparse(n)


@needs_speedkit
def test_build_as_pin_runs_build_py_with_the_opt_out(monkeypatch, tmp_path):
    sys.path.insert(0, str(REPO / "perf" / "speedkit"))
    sys.path.insert(0, str(X64))
    bap = _load("build_as_pin_0574", REPO / "perf" / "speedkit" / "build_as_pin.py")
    seen = {}
    monkeypatch.setenv(bap.x64build.MARKER_OPT_OUT_ENV, "1")   # so that the variable is restored after the test
    monkeypatch.setattr(bap.x64build, "main", lambda: seen.setdefault("env", __import__("os").environ.get(
        bap.x64build.MARKER_OPT_OUT_ENV)))
    monkeypatch.setattr(bap.x64build, "read_dll_lock", lambda: {"describe": "Release-5.4.8-1-gabc"})
    monkeypatch.setattr(bap, "make_resolver", lambda c, d: (lambda *a, **k: None))
    assert bap.main(["--commit", "a" * 40, "--describe", "pin", "--", "--src", str(tmp_path)]) == 0
    assert seen["env"] == "0"


MTAI = [("VP64MtAi.h", "VP64_MT_AI_C1"), ("VP64MtAiC2.h", "VP64_MT_AI_C2"), ("VP64MtAiC3.h", "VP64_MT_AI_C3"),
        ("VP64MtAiC4.h", "VP64_MT_AI_C4"), ("VP64MtAiC5.h", "VP64_MT_AI_C5"), ("VP64MtAiC6.h", "VP64_MT_AI_C6"),
        ("VP64MtAiC7a.h", "VP64_MT_AI_C7A"), ("VP64MtAiC7b.h", "VP64_MT_AI_C7B"), ("VP64MtAiC8.h", "VP64_MT_AI_C8"),
        ("VP64MtAiC10.h", "VP64_MT_AI_C10")]


def test_the_multithreaded_ai_children_of_5628(tmp_path):
    # ticket 5632 (MC #44622): one row per child of epic 5628 with DLL code, after the open list's row, each giving its
    # own define only when its marker is in the source (5636's VP64MtAiC5.h / VP64_MT_AI_C5 kept as it chose them)
    rows = list(b.MARKER_DEFINES)
    at = [h for h, _ in rows].index("VP64SpeedOpenList.h")
    assert rows[at + 1:at + 1 + len(MTAI)] == [(h, (d,)) for h, d in MTAI]
    for i, (h, d) in enumerate(MTAI):
        assert b.marker_defines(source(tmp_path / str(i), h)) == [d]
    # a C2 tree carries C1's marker too: both defines, C1 first
    assert b.marker_defines(source(tmp_path / "c2", "VP64MtAiC2.h", "VP64MtAi.h")) == ["VP64_MT_AI_C1", "VP64_MT_AI_C2"]
    # the source of the current pin (no 5628 marker) keeps its line
    pin = source(tmp_path / "pin", "VP64SpeedOpenList.h", "VP64SpeedP4.h")
    assert not any("VP64_MT_AI" in a for a in b.cl_args(pin, "release", True, None, None))


def test_speed_targets_row(tmp_path, monkeypatch):
    # ticket 5835: the plain target distances go on with their marker header, after every row that was there before; a
    # source without the header (every pin up to b44ba16e5) does not get the define; the opt-out turns it off too
    assert b.marker_defines(source(tmp_path / "h", "VP64SpeedTargets.h")) == ["VP64_SPEED_TARGETS"]
    got = b.cl_args(source(tmp_path / "a", "VP64SpeedP3.h", "VP64MtAiC10.h", "VP64SpeedTargets.h"), "release", True, None, None)
    assert got.index("/DVP64_SPEED_TARGETS") == got.index("/DVP64_MT_AI_C10") + 1
    old = b.cl_args(source(tmp_path / "o", "VP64SpeedP3.h", "VP64MtAiC10.h"), "release", True, None, None)
    assert "/DVP64_SPEED_TARGETS" not in old
    monkeypatch.setenv(b.MARKER_OPT_OUT_ENV, "0")
    assert b.marker_defines(source(tmp_path / "f", "VP64SpeedTargets.h")) == []
