"""Ticket 4874 (epic 0561): the compositor's model filter and tap (shell/composite/unit_filter.cpp, the units' recogniser
generalised), on the units' stand-in host unit_filter_host.exe with --models (shell/tests/unit_filter_host.cpp: nine model
cells on the immediate and nine on a deferred context per frame; the host also plays the server: the identity set, the
control block's wantBits and setGeneration, and the reader of every tap frame, which checks the records against what it
drew and acks). Design and results: research/05-graphics-composition/city-renderer.md section 10.

Cells (per context): 0 block (cities), 1 single (cities, DrawIndexed, cb0 per draw), 2 instanced (landmarks), 3 skinned
(landmarks), 4 skinned (cities, two instances), 5 instanced not in the set, 6 instanced with another t0 (same buffers and
range: the euro/medit case), 7 instanced without a depth view (the mask's form), 8 the mask pass (pass 1).

Every negative test checks the outputs (cells, records, filterState2, counters, log lines) and the host's exit code.
Run: `python -I -m pytest shell/tests/test_model_filter.py` with C5_SHELL_BUILD set to a build of shell/build.cmd (plain or
asan) and PYTEST_DISABLE_PLUGIN_AUTOLOAD=1. A missing binary fails (no skip).
"""
import hashlib
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import pytest  # noqa: E402

import shellrun  # noqa: E402
from test_unit_filter import KEYS, host_exe, parse  # noqa: E402

CITIES, LANDMARKS = 0x2, 0x4
CAN = 0x1
R_PATH2_REFUSED, R_PATH2_NOT_RUN, R_EXCEPTION, R_NO_DROP, R_MODE_OFF, R_TABLE_REFUSED, R_MARK_FULL, R_NO_HOOKS = range(1, 9)
R_NO_SET, R_TAP_FAILED = 9, 10
CELL_BITS = [CITIES, CITIES, LANDMARKS, LANDMARKS, CITIES, 0, 0, 0, 0]   # the bit under which each cell may be dropped
ALL_P = "P" * 9
UNITS_DROPPED = "D" * 6 + "P" * 6


def cannot(reason):
    return 0x2 | (reason << 8)


def fs2(cities, landmarks):
    return cities | (landmarks << 16)


def expect(bits):
    """The cell string when `bits` are latched (and the record is complete)."""
    return "".join("D" if b & bits else "P" for b in CELL_BITS)


@pytest.fixture(scope="session")
def mtable(tmp_path_factory, hidden_desktop):
    """The test table with the model programs: 0..11 the units' shaders, 12..21 the host's model shaders 14..23."""
    d = tmp_path_factory.mktemp("mfdump")
    p = shellrun.launch([str(host_exe()), "--dump", str(d), "--log", str(d / "dump.log")], hidden_desktop)
    try:
        assert p.wait(60) == 0, shellrun.tail(d / "dump.log", 10)
    finally:
        p.kill()
        p.close()
    dig = [hashlib.sha256((d / ("shader%02d.bin" % i)).read_bytes()).hexdigest() for i in range(24)]
    assert len(set(dig)) == 24, "the host's 24 shaders must be distinct"
    lines = ["%d %s" % (i, dig[i]) for i in range(12)] + ["%d %s" % (12 + j, dig[14 + j]) for j in range(10)]
    t = d / "mtable.txt"
    t.write_text("# test table (4874)\n" + "\n".join(lines) + "\n", encoding="utf-8")
    partial = d / "partial.txt"   # the model part incomplete: refused whole
    partial.write_text("\n".join(lines[:-1]) + "\n", encoding="utf-8")
    return t, partial


class Mf:
    def __init__(self, run, table):
        self.run = run
        self.table = table
        self.code = None
        run.set_ini(**KEYS)

    def go(self, *args, env=None, seconds=90, table=None, expect_code=0, hold=False):
        # ticket 0788: the tests below pin the frame a cell's drops start in, so they run with the one-frame hold of a newly
        # droppable key off (C5_SHELL_MODEL_HOLD=0, the diagnostic switch); the hold's own tests (hold=True) run the product's default
        e = {"VPSHELL_LOG": str(self.run.composite_log), "VPSHELL_SECTION": self.run.section,
             "VPSHELL_UNIT_FILTER_TABLE": str(table or self.table)}
        if not hold:
            e["C5_SHELL_MODEL_HOLD"] = "0"
        e.update(env or {})
        cmd = [str(host_exe()), "--dll", str(self.run.dll), "--log", str(self.run.host_log), "--section", self.run.section,
               "--models", *args]
        p = shellrun.launch(cmd, self.run.desktop, env=e)
        self.code = p.wait(seconds)
        if self.code is None:
            p.kill()
        p.close()
        assert self.code == expect_code, (self.code, shellrun.tail(self.run.host_log, 12), shellrun.tail(self.run.composite_log, 12))
        return self

    def mframes(self):
        out = []
        for ln in self.run.log_lines("host"):
            m = re.search(r"\] M (\d+) imm=(\w+) def=(\w+) fs2=0x([0-9A-F]+) dc=(\d+) dl=(\d+) pc=(\d+) pl=(\d+) seq=(\d+) nd=(\d+) "
                          r"ndrop=(\d+) check=(.*)$", ln)
            if m:
                out.append(dict(f=int(m.group(1)), imm=m.group(2), def_=m.group(3), fs2=int(m.group(4), 16), dc=int(m.group(5)),
                                dl=int(m.group(6)), pc=int(m.group(7)), pl=int(m.group(8)), seq=int(m.group(9)), nd=int(m.group(10)),
                                ndrop=int(m.group(11)), check=m.group(12).strip()))
        return out

    def uframes(self):
        out = []
        for ln in self.run.log_lines("host"):
            m = re.search(r"\] F (\d+) imm=(\w+) def=(\w+) latched=(\d+) .* fstate=0x([0-9A-F]+)", ln)
            if m:
                out.append(dict(f=int(m.group(1)), imm=m.group(2), def_=m.group(3), latched=int(m.group(4)), fstate=int(m.group(5), 16)))
        return out

    def lines(self):
        return self.run.log_lines("composite")

    def mtotals(self):
        # ticket 0876 step 2: only whole lines (" progs " ends each): at the host's exit the log writer may be ended in the
        # middle of the last one ("the log's lock was held by an ended thread", shell/composite/log_queue.h, 2026-11-29)
        t = [ln for ln in self.lines() if "modelfilter totals:" in ln and " progs " in ln]
        assert t, "no 'modelfilter totals:' line; composite log tail: %s" % shellrun.tail(self.run.composite_log, 12)
        return parse(t[-1])


@pytest.fixture
def mf(tmp_path, hidden_desktop, built, request, mtable):
    r = shellrun.Run(tmp_path / "run", hidden_desktop, "mf" + request.node.name[-18:].replace("[", "_").replace("]", ""))
    m = Mf(r, mtable[0])
    yield m
    r.stop()


def warmup_ok(cells, bits):
    """Before every copy covers its draw: a latched cell may still pass, an unlatched one never drops."""
    return all(c == "P" or (c == "D" and CELL_BITS[i] & bits) for i, c in enumerate(cells))


def check_drops(fr, bits, first, imm=True, deferred=True):
    """From frame `first` on, the cells latched under `bits` are dropped (and every record checked). Before it the copies
    warm up (the skinned palette's high-water mark is known one frame after the slot-1 ids: its cells drop a frame later):
    a latched cell may pass, nothing else drops, and every frame's records still check."""
    assert fr, "no M lines"
    for x in fr:
        for on, got in ((imm, x["imm"]), (deferred, x["def_"])):
            if not on:
                continue
            if x["f"] >= first:
                assert got == expect(bits), (x, expect(bits))
            else:
                assert warmup_ok(got, bits), x
        if x["seq"] and bits:
            assert x["check"] == "ok", x


# ---------------------------------------------------------------------------------------------------------------------
# The drop rule per class and bit, the tap's records (path 1: the host's shaders created after the hooks)
# ---------------------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize("word", [CITIES, LANDMARKS, CITIES | LANDMARKS])
def test_each_bit_drops_its_classes(mf, word):
    """Latched from frame 0's Present: the tap starts in frame 1 (the draws mark the buffers it copies), the copies exist
    from frame 2's Unmaps, so the drops start in frame 2, on both contexts; every frame's records equal what was drawn."""
    mf.go("--frames", "8", "--word", "0:%d" % word)
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(8))
    check_drops(fr, word, 3)
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[1:]), [(x["f"], hex(x["fs2"])) for x in fr]
    last = fr[-1]
    # the mode block's counts equal the dropped cells read back, per bit
    n_c = sum(1 for x in fr for cells in (x["imm"], x["def_"]) for i, ch in enumerate(cells) if ch == "D" and CELL_BITS[i] == CITIES)
    n_l = sum(1 for x in fr for cells in (x["imm"], x["def_"]) for i, ch in enumerate(cells) if ch == "D" and CELL_BITS[i] == LANDMARKS)
    assert (last["dc"], last["dl"]) == (n_c, n_l), last
    # passed while latched: cells 5, 6 (not in the set) when landmarks are latched; cell 7 has no depth view; frame 1's
    # draws had no copy yet
    t = mf.mtotals()
    assert t["off"] == 0 and t["tapped"] > 0 and t["mismatch"] == 0 and t["place_miss"] == 0, t
    if word & LANDMARKS:
        assert t["not_in_set"] > 0 and t["no_dsv"] > 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]
    # the units' cells are untouched by the model bits
    assert all(x["imm"] == "P" * 12 and x["def_"] == "P" * 12 for x in mf.uframes())


def test_models_and_units_together(mf):
    mf.go("--frames", "6", "--word", "0:7")
    fr = mf.mframes()
    check_drops(fr, CITIES | LANDMARKS, 3)
    uf = mf.uframes()
    assert all(x["imm"] == UNITS_DROPPED and x["def_"] == UNITS_DROPPED for x in uf if x["f"] >= 1), uf
    assert all(x["fstate"] == 0x1 for x in uf[1:]), uf


def test_word_cleared_stops_the_drops(mf):
    mf.go("--frames", "9", "--word", "0:6", "--word", "5:0:mid")
    fr = mf.mframes()
    for x in fr:
        if x["f"] == 2:
            assert warmup_ok(x["imm"], 6) and warmup_ok(x["def_"], 6), x
            continue
        want = expect(6) if 3 <= x["f"] <= 5 else ALL_P
        assert x["imm"] == want and x["def_"] == want, x


def test_deferred_list_recorded_before_the_maps(mf):
    """The deferred list is recorded before the immediate context's Maps of the frame: its records read the immediate
    copies at its ExecuteCommandList, so they hold this frame's contents (the reader checks them)."""
    mf.go("--frames", "8", "--word", "0:6", "--defer-early")
    fr = mf.mframes()
    # frame 1: the deferred draws, recorded first, mark the buffers, so the immediate Maps of frame 1 are copied and the
    # immediate cells drop at once; the deferred ones find a copy from frame 2 on
    check_drops(fr, 6, 2, deferred=False)
    check_drops(fr, 6, 3, imm=False)


def race_totals(mf):
    got = [re.search(r"modelfilter race totals: skin_pend_reads=(\d+) copy_moves=(\d+)", ln) for ln in mf.lines()]
    got = [m for m in got if m]
    return (int(got[-1].group(1)), int(got[-1].group(2))) if got else (0, 0)


def test_race_deferred_skinned_draws_and_immediate_maps(mf):
    """Ticket 5221 (fork #50): an EXE worker thread records skinned draws on a deferred context while the render thread
    maps their instance ids on the immediate context (--race: a second deferred context on a thread of its own, which
    never maps the ids, so its draws read the immediate context's copy). With every Unmap moving the copy to fresh memory
    and releasing the old one (model_test_copy_move=1) and the read window widened (model_test_read_spin), a read of that
    copy outside the copy lock is a read of released memory: the access violation of fork #50 (filterState 0x302). With
    the lock: no exception, the filters on, every frame's drops and records as without the race."""
    mf.go("--frames", "8", "--word", "0:6", "--race", "1500", seconds=240,
          env={"VPSHELL_MODEL_TEST_COPY_MOVE": "1", "VPSHELL_MODEL_TEST_READ_SPIN": "300"})
    assert any("model_test_copy_move=1 model_test_read_spin=300 (TEST ONLY" in ln for ln in mf.lines())
    loud = [ln for ln in mf.lines() if "LOUD: EXCEPTION" in ln]
    assert not loud, loud
    races = [ln for ln in mf.run.log_lines("host") if re.search(r"\] R \d+ draws=\d+ maps=\d+", ln)]
    assert len(races) == 7, races
    reads, moves = race_totals(mf)
    assert reads >= 1000 and moves >= 1000, (reads, moves)   # the race ran: deferred reads of the pending copy, moved copies
    fr = mf.mframes()
    check_drops(fr, 6, 3)
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[3:]), [hex(x["fs2"]) for x in fr]
    assert all(x["fstate"] != cannot(R_EXCEPTION) for x in mf.uframes()), mf.uframes()


def bb_worker_lines(mf):
    """Ticket 5246: the host's "BB <f> draws= rel_worker= rel_main=" lines, as tuples."""
    out = []
    for ln in mf.run.log_lines("host"):
        m = re.search(r"\] BB (\d+) draws=(\d+) rel_worker=(\d+) rel_main=(\d+)", ln)
        if m:
            out.append(tuple(int(g) for g in m.groups()))
    return out


def target_totals(mf):
    got = [re.search(r"modelfilter target totals: probes=(\d+) bb_record=(\d+) bb_wait=(\d+)", ln) for ln in mf.lines()]
    got = [m for m in got if m]
    return tuple(int(g) for g in got[-1].groups()) if got else None


def test_back_buffer_target_takes_no_reference_on_a_worker(mf):
    """Ticket 5246 (fork #50 on 0.1b7: 'EXCEPTION 0xC0000005 in the draw detour at dxgi.dll+0x44462 (read of 0xFFFFFFFF)'
    on an EXE worker thread, RTSS in the game). The model filter's draw detour asked a changed target's size by
    GetResource on the render-target view; for a view of the swap chain's back buffer that runs the back buffer's AddRef,
    QueryInterface and Release, which are the swap chain's, in dxgi, where RTSS writes its jump while the game runs (0895's
    race). --bb-worker: a worker thread records the block cell 200 times into the back buffer and 200 times into the
    offscreen target, alternating (every draw a target change), and the host counts the back buffer's Release per thread.
    With the fix the back buffer is never released on the worker (at most once: the first sight of its view, as the
    composite's bind handler does since 0895); the back-buffer targets are answered from the composite's record; no
    exception; the frame's own drops and records as without the worker."""
    mf.go("--frames", "8", "--word", "0:6", "--bb-worker", "200", seconds=240)
    assert any("bb-worker: back buffer" in ln for ln in mf.run.log_lines("host")), mf.run.log_lines("host")[-5:]
    bb = bb_worker_lines(mf)
    assert len(bb) == 7 and bb[-1][1] == 7 * 400, bb   # every frame's worker ran all its draws
    assert bb[-1][2] <= 1, ("the back buffer was released on the worker thread", bb[-1])
    loud = [ln for ln in mf.lines() if "LOUD: EXCEPTION" in ln]
    assert not loud, loud
    tgt = target_totals(mf)
    assert tgt is not None and tgt[1] >= 7 * 200 and tgt[2] == 0, tgt   # each change into the back buffer: from the record
    assert tgt[0] >= 7 * 200, tgt                                         # each change into the offscreen target: probed
    fr = mf.mframes()
    check_drops(fr, 6, 3)
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[3:]), [hex(x["fs2"]) for x in fr]
    assert all(x["fstate"] != cannot(R_EXCEPTION) for x in mf.uframes()), mf.uframes()


def test_race_keys_unset_log_nothing(mf):
    """Ticket 5221: without the TEST ONLY keys the race counters are not logged (the product's lines are unchanged)."""
    mf.go("--frames", "4", "--word", "0:6", "--race", "50")
    assert not any("modelfilter race totals" in ln or "model_test_copy_move" in ln for ln in mf.lines())
    assert not [ln for ln in mf.lines() if "LOUD: EXCEPTION" in ln]


def test_want_bits_tap_without_drops(mf):
    """wantBits without the mode bit: the server's classes are tapped (passed records), nothing is dropped."""
    mf.go("--frames", "6", "--want", "6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert any(x["nd"] > 0 for x in fr) and all(x["ndrop"] == 0 and x["check"] == "ok" for x in fr if x["seq"]), fr


def test_tap_passed_test_key(mf):
    mf.run.set_ini(model_tap_passed="1")
    mf.go("--frames", "5")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr) and any(x["nd"] >= 10 for x in fr), fr
    assert any("model_tap_passed=1 - TEST ONLY" in ln for ln in mf.lines())


def test_budget_passes_what_does_not_fit(mf):
    """A slot of 256 KB (budget half of it) and a block cell of 4,000 instances (256,000 bytes): the block cell passes
    (budget), every other cell is still dropped with a complete record."""
    mf.run.set_ini(model_tap_slot_kb="256")
    mf.go("--frames", "6", "--word", "0:6", "--minst", "4000")
    fr = mf.mframes()
    want = "P" + expect(6)[1:]
    assert all(x["imm"] == want and x["def_"] == want and x["check"] == "ok" for x in fr if x["f"] >= 3), fr
    t = mf.mtotals()
    assert t["budget"] > 0 and t["budget_fail"] > 0, t


# ---------------------------------------------------------------------------------------------------------------------
# The identity set: refusals, each with nothing dropped and filterState2 "no identity set"
# ---------------------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize("kind,name", [("none", None), ("torn", "torn"), ("badhash", "hash"), ("badmagic", "magic"),
                                       ("pidother", "another server"), ("badversion", "version"), ("bounds", "bounds"),
                                       ("gen", "generation")])
def test_identity_set_refused(mf, kind, name):
    mf.go("--frames", "6", "--word", "0:6", "--mset", kind)
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P and x["ndrop"] == 0 for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_NO_SET), cannot(R_NO_SET)) for x in fr[1:]), [hex(x["fs2"]) for x in fr]
    loud = [ln for ln in mf.lines() if "model_filter: LOUD" in ln]
    assert len(loud) == 2 and all("no identity set of this server" in ln for ln in loud), loud
    if name:
        assert any(re.search(r"model_filter: identity set generation 1 of server \d+: %s" % re.escape(name), ln) for ln in mf.lines()), \
            [ln for ln in mf.lines() if "identity set" in ln]
    t = mf.mtotals()
    assert t["set_keys"] == 0 and t["dropped_cities"] == 0 and t["dropped_landmarks"] == 0, t


def test_set_all_test_key(mf):
    """model_filter_set=all (TEST ONLY, for the live P5 check without a server): every fully hashed key counts as in the
    set under its class's bit (skinned: landmarks); only the depth-view and the pass rules still pass draws."""
    mf.go("--frames", "6", "--word", "0:6", "--mset", "none", env={"VPSHELL_MODEL_FILTER_SET": "all"})
    fr = mf.mframes()
    assert all(x["imm"] == "DDDDDDDPP" and x["def_"] == "DDDDDDDPP" for x in fr if x["f"] >= 3), fr
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[1:]), [hex(x["fs2"]) for x in fr]
    assert any("model_filter_set=all - TEST ONLY" in ln and "LOUD" in ln for ln in mf.lines())


def test_read_back_of_parts_created_before_the_hooks(mf):
    """--early: the meshes and textures exist before the composite is loaded (not in its creation table). The first draws
    pass (uh_*_miss), each part is read back once (staging copy, a later Present's map), hashed as at creation, and the
    draws drop from then on with complete records."""
    mf.go("--frames", "10", "--word", "0:6", "--early")
    fr = mf.mframes()
    assert fr[1]["imm"] == ALL_P, fr[1]
    assert all(x["imm"] == expect(6) and x["def_"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 6), fr
    t = mf.mtotals()
    assert t["uh_ib_miss"] > 0 and t["uh_vb_miss"] > 0 and t["uh_tex_miss"] > 0, t
    # six index buffers, six vertex buffers, t0 (two), t1, t2-t4: 18 read back, none failed
    assert t["rb_hashed"] == 18 and t["rb_failed"] == 0 and t["rb_pending"] == 0, t


def test_a_later_write_clears_the_identity(mf):
    """UpdateSubresource into t0 after its hash: its identity is cleared (counted, never read back again), so every cell
    that binds it passes from that frame on; cell 6 (the other t0, not in the set) passes anyway."""
    mf.go("--frames", "9", "--word", "0:6", "--write-at", "5")
    fr = mf.mframes()
    assert all(x["imm"] == expect(6) for x in fr if 3 <= x["f"] <= 4), fr
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr if x["f"] >= 5), fr
    t = mf.mtotals()
    assert t["write_cleared"] >= 1 and t["uh_tex_noid"] > 0 and t["rb_new"] == 0, t


def test_identity_set_late(mf):
    """The set published at frame 4: no drops before (filterState2 no set while latched), drops after."""
    mf.go("--frames", "9", "--word", "0:6", "--set-at", "4")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr if x["f"] <= 4), fr
    assert all(x["imm"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 6), fr
    assert fr[2]["fs2"] == fs2(cannot(R_NO_SET), cannot(R_NO_SET)) and fr[-1]["fs2"] == fs2(CAN, CAN), [hex(x["fs2"]) for x in fr]


# ---------------------------------------------------------------------------------------------------------------------
# Keys, kill switch, faults
# ---------------------------------------------------------------------------------------------------------------------
def test_model_filter_off(mf):
    mf.run.set_ini(model_filter="off")
    mf.go("--frames", "5", "--word", "0:6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_MODE_OFF), cannot(R_MODE_OFF)) for x in fr), [hex(x["fs2"]) for x in fr]
    assert any("model_filter=off - TEST ONLY" in ln for ln in mf.lines())
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln]


def test_model_filter_on(mf):
    mf.run.set_ini(model_filter="on")
    mf.go("--frames", "6")
    fr = mf.mframes()
    check_drops(fr, 6, 2)   # the bits are taken as set from the host's first Present: the tap runs in frame 0
    assert any("model_filter=on - TEST ONLY" in ln for ln in mf.lines())


@pytest.mark.parametrize("key,value,text", [("model_filter", "sometimes", "CONFIG ERROR model_filter='sometimes'"),
                                            ("model_tap_slot_kb", "100", "CONFIG ERROR model_tap_slot_kb='100'"),
                                            ("model_tap_slot_kb", "300", "CONFIG ERROR model_tap_slot_kb='300'"),
                                            ("model_map_cache", "2", "CONFIG ERROR model_map_cache='2'"),
                                            ("model_publish_async", "2", "CONFIG ERROR model_publish_async='2'"),
                                            ("model_merge_async", "2", "CONFIG ERROR model_merge_async='2'")])
def test_bad_key_values(mf, key, value, text):
    mf.run.set_ini(**{key: value})
    mf.go("--frames", "5", "--word", "0:6")
    assert any(text in ln for ln in mf.lines()), [ln for ln in mf.lines() if "CONFIG" in ln]
    check_drops(mf.mframes(), 6, 3)   # auto and the default slot


@pytest.mark.parametrize("async_", ["default", "1", "0"])
def test_publication_on_its_worker_or_the_main_thread(mf, async_):
    """Ticket 0876: model_publish_async=1 (the default) writes every frame of the tap on the publication's worker thread,
    0 in the Present hook (the path before it). Both publish one frame per Present with the same drops and records (the
    host reads each frame after VPShell_ModelPublishWait and checks it against what it drew); the counters say which
    thread wrote them, and the ExecuteCommandList hook's placements are timed (place_ms, place_n)."""
    if async_ != "default":
        mf.run.set_ini(model_publish_async=async_)
    mf.go("--frames", "8", "--word", "0:6")
    assert any("publish wait export found" in ln for ln in mf.run.log_lines("host")), shellrun.tail(mf.run.host_log, 12)
    fr = mf.mframes()
    check_drops(fr, 6, 3)
    seqs = [x["seq"] for x in fr if x["seq"]]
    # one new frame per Present once the latch taps (frame 0's Present may have nothing to publish yet)
    assert len(seqs) >= len(fr) - 1 and seqs == list(range(seqs[0], seqs[0] + len(seqs))), [x["seq"] for x in fr]
    assert all(x["check"] == "ok" for x in fr if x["seq"]), fr
    t = mf.mtotals()
    worker = async_ != "0"
    assert t["pub_async"] == (1 if worker else 0), t
    assert t["published"] > 0 and t["pub_kb"] > 0 and float(t["publish_ms"]) > 0, t
    if worker:
        # every frame went to the worker (a stats line written between a hand-off and its write counts it once more)
        assert t["published"] <= t["pub_async_n"] <= t["published"] + 1, t
        assert any("model publication runs on its worker thread" in ln for ln in mf.lines())
    else:
        assert t["pub_async_n"] == 0 and t["pub_join_waits"] == 0, t
        assert any("model_filter: model_publish_async=0" in ln for ln in mf.lines())
    assert t["place_n"] > 0 and "place_ms" in t, t   # the deferred list executed every frame
    assert t["off"] == 0 and t["place_miss"] == 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]


def _never_drops_unreported(fr):
    """Ticket 5659: a frame drops a cell only when the Present before it reported the bit droppable (filterState2 can drop),
    so the server never draws a class the EXE also draws without a CANNOT_DROP it can act on (D118)."""
    for prev, x in zip(fr, fr[1:]):
        dropped = "D" in x["imm"] or "D" in x["def_"]
        if dropped:
            assert prev["fs2"] == fs2(CAN, CAN), (prev, x)


@pytest.mark.parametrize("async_", ["1", "0"])
def test_refused_data_map_is_retried_then_drops(mf, async_):
    """Ticket 5659 (fork issue 99): the tap's data section is mapped once; a refused map (here the first three, faked as error
    1455, the system's commit limit) is retried at each Present. Meanwhile nothing is dropped, nothing is published and the
    model bits read "not reported yet" (never cannot drop: the server would end the game; never can drop: it would draw
    them too); then the filter drops and every frame's records check, with one LOUD line and one recovery line."""
    mf.run.set_ini(model_publish_async=async_)
    mf.go("--frames", "14", "--word", "0:6", env={"VPSHELL_MODEL_TAP_TEST": "view_fail:3"})
    lines = mf.lines()
    loud = [ln for ln in lines if "model_filter: LOUD" in ln]
    assert len(loud) == 1, loud
    assert "MapViewOfFile 1455 = ERROR_COMMITMENT_LIMIT" in loud[0] and "page file" in loud[0] and "retried at each Present" in loud[0], loud
    assert any("data section is mapped after 3 refused tries" in ln for ln in lines), [ln for ln in lines if "data section" in ln]
    assert not any("the tap failed" in ln for ln in lines)
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(14)), [x["f"] for x in fr]
    # frame 0's Present may still lack the identity set (cannot drop: no set, as without 5659); from then on only "not
    # reported yet" while the map is retried, then can drop: never "the tap failed"
    assert all(x["fs2"] in (0, fs2(CAN, CAN)) for x in fr[1:]), [(x["f"], hex(x["fs2"])) for x in fr]
    assert not any((x["fs2"] >> 8) & 0xFF == R_TAP_FAILED for x in fr), [(x["f"], hex(x["fs2"])) for x in fr]
    first_can = next(i for i, x in enumerate(fr) if x["fs2"] == fs2(CAN, CAN))
    assert first_can >= 1, [(x["f"], hex(x["fs2"])) for x in fr]
    for x in fr[: first_can + 1]:   # nothing dropped while retried, nor in the frame the first "can drop" latches for
        assert x["imm"] == ALL_P and x["def_"] == ALL_P, x
    assert all(x["seq"] == 0 for x in fr[:first_can]), fr[:first_can]   # nothing published while retried
    _never_drops_unreported(fr)
    check_drops(fr, 6, first_can + 3)
    assert fr[-1]["fs2"] == fs2(CAN, CAN), fr[-1]
    t = mf.mtotals()
    assert t["off"] == 0 and t["published"] > 0 and t["mismatch"] == 0, t


def test_refused_data_map_past_the_bound_fails_loud(mf):
    """Ticket 5659, the negative arm: every map refused (1455) past model_tap_retry_ms: the tap fails LOUD once, naming the
    commit limit and the page file and the refusals, nothing is ever dropped or published, filterState2 says cannot drop
    (the tap failed) for both bits (the server's D118 step), and the host ends normally."""
    mf.go("--frames", "300", "--word", "0:6", env={"VPSHELL_MODEL_TAP_TEST": "view_fail:always", "VPSHELL_MODEL_TAP_RETRY_MS": "30"})
    lines = mf.lines()
    failed = [ln for ln in lines if "model_filter: LOUD: the tap failed (" in ln]
    assert len(failed) == 1, [ln for ln in lines if "LOUD" in ln]
    assert "MapViewOfFile 1455 = ERROR_COMMITMENT_LIMIT" in failed[0] and "page file" in failed[0], failed
    assert re.search(r"refused \d+ times in \d+ ms", failed[0]), failed
    assert not any("data section is mapped after" in ln for ln in lines)
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P and x["seq"] == 0 for x in fr), fr
    assert not any((x["fs2"] & 0xFF) == CAN or ((x["fs2"] >> 16) & 0xFF) == CAN for x in fr), [hex(x["fs2"]) for x in fr]
    assert fr[-1]["fs2"] == fs2(cannot(R_TAP_FAILED), cannot(R_TAP_FAILED)), hex(fr[-1]["fs2"])


def _cpu_frames(m):
    """Ticket 5661: the host's C lines (the CPU-built cells, test_cpu_meshes.py's form): frame -> cells."""
    out = {}
    for ln in m.run.log_lines("host"):
        x = re.search(r"\] C (\d+) cells=(\w+) held=(\d+) geom_gen=(\d+) set_gen=(\d+) check=(.*)$", ln)
        if x:
            out[int(x.group(1))] = x.group(2)
    return out


def _published_at(m, gen):
    """Ticket 5661: the frame the host (as the server) published identity set generation `gen` in (its CPU keys)."""
    for ln in m.run.log_lines("host"):
        x = re.search(r"cpu keys published in set generation %d at frame (\d+)" % gen, ln)
        if x:
            return int(x.group(1))
    raise AssertionError("generation %d was never published" % gen)


def _set_reason(x, reason):
    return (x["fs2"] >> 8) & 0xFF == reason and x["fs2"] & 0xFF == 0x2 or (x["fs2"] >> 24) & 0xFF == reason and (x["fs2"] >> 16) & 0xFF == 0x2


def test_refused_set_map_first_set_is_retried_then_drops(mf):
    """Ticket 5661 (5659's follow-up): the FIRST identity set's map refused three times (faked as error 1455, the system's
    commit limit). There is no set to keep, so nothing is dropped and the model bits read "not reported yet" (never cannot
    drop: no identity set, which the server's D118 step would read as fatal while a bit is held); the read is retried at each
    Present, then the set is applied, the drops start and every record checks. One LOUD line naming the commit limit and
    the page file, one recovery line."""
    mf.go("--frames", "14", "--word", "0:6", env={"VPSHELL_MODEL_TAP_TEST": "set_fail:1:3"})
    lines = mf.lines()
    loud = [ln for ln in lines if "model_filter: LOUD: identity set generation 1 " in ln]
    assert len(loud) == 1, [ln for ln in lines if "LOUD" in ln]
    assert "MapViewOfFile 1455 = ERROR_COMMITMENT_LIMIT" in loud[0] and "page file" in loud[0] and "no set yet" in loud[0], loud
    assert any("identity set generation 1 read after 3 refused tries" in ln for ln in lines), [ln for ln in lines if "identity set" in ln]
    assert not any("the tap failed" in ln or "no identity set of this server" in ln for ln in lines), [ln for ln in lines if "LOUD" in ln]
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(14)), [x["f"] for x in fr]
    assert not any(_set_reason(x, R_NO_SET) or _set_reason(x, R_TAP_FAILED) for x in fr[1:]), [(x["f"], hex(x["fs2"])) for x in fr]
    assert all(x["fs2"] in (0, fs2(CAN, CAN)) for x in fr[1:]), [(x["f"], hex(x["fs2"])) for x in fr]
    first_can = next(i for i, x in enumerate(fr) if i >= 1 and x["fs2"] == fs2(CAN, CAN))
    assert first_can >= 2 and all(x["fs2"] == 0 for x in fr[1:first_can]), [(x["f"], hex(x["fs2"])) for x in fr]
    for x in fr[: first_can + 1]:   # nothing dropped while the set's read is retried, nor in the frame latched at the first "can"
        assert x["imm"] == ALL_P and x["def_"] == ALL_P, x
    _never_drops_unreported(fr)
    check_drops(fr, 6, first_can + 3)
    assert fr[-1]["fs2"] == fs2(CAN, CAN), fr[-1]
    t = mf.mtotals()
    assert t["off"] == 0 and t["published"] > 0 and t["mismatch"] == 0, t


def test_refused_set_map_later_generation_keeps_the_set(mf):
    """Ticket 5661: a LATER generation's map refused four times (faked 1455). Generation 1 (the five model keys) is applied
    and the cities bit is latched; the host (as the server) then publishes generation 2 with the two CPU-built keys
    (--cpu --cpu-set held). While generation 2's read is refused, generation 1 is KEPT: the model cells go on being dropped
    with complete records (before 5661 the set was dropped first: "no identity set" while the bit is latched, the D118
    end), the CPU-built cells stay the EXE's (passed: not in the kept set, so not drawn twice), filterState2 stays "can
    drop"; then generation 2 is read and the CPU-built cells are dropped as well (nothing lost)."""
    mf.go("--cpu", "--cpu-set", "held", "--frames", "26", "--word", "0:%d" % CITIES, "--want", "0x6",
          env={"VPSHELL_MODEL_TAP_TEST": "set_fail:2:4"})
    lines = mf.lines()
    loud = [ln for ln in lines if "model_filter: LOUD" in ln]
    assert len(loud) == 1, loud
    assert "identity set generation 2 " in loud[0] and "MapViewOfFile 1455 = ERROR_COMMITMENT_LIMIT" in loud[0] and "page file" in loud[0] \
        and "generation 1 (5 keys) is kept" in loud[0], loud
    assert any("identity set generation 2 read after 4 refused tries" in ln for ln in lines), [ln for ln in lines if "identity set" in ln]
    assert any(re.search(r"identity set generation 2 of server \d+: ok", ln) for ln in lines), [ln for ln in lines if "identity set" in ln]
    pub = _published_at(mf, 2)
    c = _cpu_frames(mf)
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(26)), [x["f"] for x in fr]
    want = expect(CITIES)
    d0 = next(x["f"] for x in fr if x["imm"] == want and x["def_"] == want)
    assert d0 <= pub + 1, (d0, pub, fr)
    # the kept set: from the first full drop to the end the model cells never stop being dropped (no frame without a set)
    assert all(x["imm"] == want and x["def_"] == want and x["check"] == "ok" for x in fr if x["f"] >= d0), fr
    assert all(x["fs2"] & 0xFF == CAN for x in fr if x["f"] >= d0), [(x["f"], hex(x["fs2"])) for x in fr]
    assert not any(_set_reason(x, R_NO_SET) or _set_reason(x, R_TAP_FAILED) for x in fr if x["f"] >= 1), [(x["f"], hex(x["fs2"])) for x in fr]
    # the four refused reads take four Presents at or after the publication: the CPU-built cells pass until then
    assert all(c[f] == "PP" for f in c if f <= pub + 3), (pub, c)
    assert c[max(c)] == "DD", (pub, c)
    first_dd = min(f for f in c if c[f] == "DD")
    assert all(c[f] == "DD" for f in c if f >= first_dd), c
    assert all(ch in "PD" for f in c for ch in c[f]), c
    t = mf.mtotals()
    assert t["off"] == 0 and t["mismatch"] == 0 and t["published"] > 0, t


@pytest.mark.parametrize("gen", [1, 2])
def test_refused_set_map_past_the_bound_fails_loud(mf, gen):
    """Ticket 5661, the negative arm: every map of identity set generation `gen` refused (1455) past model_tap_retry_ms:
    the tap fails LOUD once, naming the identity set, the commit limit, the page file and the refusals; from then on nothing
    is dropped and filterState2 says cannot drop (the tap failed) for both bits (the server's D118 step), and the host ends
    normally. Generation 1: nothing was ever dropped; generation 2: generation 1 was kept (its drops) until the bound."""
    args = ["--frames", "300"]
    args += ["--word", "0:6"] if gen == 1 else ["--cpu", "--cpu-set", "held", "--word", "0:%d" % CITIES, "--want", "0x6"]
    mf.go(*args, env={"VPSHELL_MODEL_TAP_TEST": "set_fail:%d:always" % gen, "VPSHELL_MODEL_TAP_RETRY_MS": "30"})
    lines = mf.lines()
    failed = [ln for ln in lines if "model_filter: LOUD: the tap failed (" in ln]
    assert len(failed) == 1, [ln for ln in lines if "LOUD" in ln]
    assert "identity set generation %d " % gen in failed[0] and "MapViewOfFile 1455 = ERROR_COMMITMENT_LIMIT" in failed[0] \
        and "page file" in failed[0], failed
    assert re.search(r"refused \d+ times in \d+ ms", failed[0]), failed
    assert not any("identity set generation %d read after" % gen in ln for ln in lines)
    kept = [ln for ln in lines if "model_filter: LOUD: identity set generation %d " % gen in ln]
    assert len(kept) == 1 and ("no set yet" if gen == 1 else "generation 1 (5 keys) is kept") in kept[0], kept
    fr = mf.mframes()
    assert len(fr) == 300, len(fr)
    assert fr[-1]["fs2"] == fs2(cannot(R_TAP_FAILED), cannot(R_TAP_FAILED)), hex(fr[-1]["fs2"])
    end = next(i for i, x in enumerate(fr) if x["fs2"] == fs2(cannot(R_TAP_FAILED), cannot(R_TAP_FAILED)))
    assert all(x["fs2"] == fs2(cannot(R_TAP_FAILED), cannot(R_TAP_FAILED)) for x in fr[end:]), [hex(x["fs2"]) for x in fr[end:]]
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr[end + 1:]), fr[end + 1:end + 4]
    assert not any(_set_reason(x, R_NO_SET) for x in fr[1:end]), [(x["f"], hex(x["fs2"])) for x in fr[:end]]
    if gen == 1:
        assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), [x for x in fr if x["imm"] != ALL_P][:3]
    else:
        assert any(x["imm"] == expect(CITIES) for x in fr[:end]), fr[:end]   # generation 1's drops until the bound
        assert all(v != "DD" for v in _cpu_frames(mf).values()), _cpu_frames(mf)
    _never_drops_unreported(fr)


def kframes(m):
    """Ticket 0876 step 2: the host's K lines, frame -> (image hash, bytes, rows, constants, targets) of the tap frame read."""
    out = {}
    for ln in m.run.log_lines("host"):
        k = re.search(r"\] K (\d+) fnv=([0-9a-f]{16}) bytes=(\d+) rows=(\d+) consts=(\d+) targets=(\d+)", ln)
        if k:
            out[int(k.group(1))] = (k.group(2), int(k.group(3)), int(k.group(4)), int(k.group(5)), int(k.group(6)))
    return out


# (model_publish_async, model_merge_async, the expected merge_async counter): the code before 0876, step 1, step 2, its verify
MERGE_ARMS = [("0", None, 0), ("1", "0", 0), ("1", None, 1), ("1", "verify", 2)]


@pytest.mark.parametrize("extra", [(), ("--defer-early",), ("--map-def",)])
def test_merge_on_the_worker_same_frame_bytes(tmp_path, hidden_desktop, built, mtable, extra):
    """Ticket 0876 step 2: with model_merge_async=1 (the default) each ExecuteCommandList only resolves its list's references
    (the shadow copies as they are at that execution) and queues the list; the publication's worker merges the queue into
    the frame with the constants' hash table. Every tap frame's image (its FNV-1a hash over all bytes after the header, its
    size and counts) must be the same, frame by frame, as with the merge on the main thread (model_merge_async=0, 0876 step
    1) and with the code before 0876 (model_publish_async=0); verify checks every constant's dedup against the linear search
    (merge_diff 0). Variants: the deferred list recorded before the immediate context's Maps (its references resolved at
    the execution), and the deferred context's own WRITE_DISCARD maps."""
    images = {}
    first = 3 if "--defer-early" not in extra else 4
    for pub, merge, want in MERGE_ARMS:
        tag = "p%s_m%s" % (pub, merge or "d")
        r = shellrun.Run(tmp_path / tag, hidden_desktop, "mfmerge" + tag)
        try:
            m = Mf(r, mtable[0])
            m.run.set_ini(model_publish_async=pub)
            if merge is not None:
                m.run.set_ini(model_merge_async=merge)
            m.go("--frames", "10", "--word", "0:6", *extra)
            fr = m.mframes()
            check_drops(fr, 6, first)
            assert all(x["check"] == "ok" for x in fr if x["seq"]), fr
            k = kframes(m)
            assert len(k) == len(fr) and sum(1 for v in k.values() if v[1]) >= len(fr) - 1, (k, fr)
            # the frame's image with the draw decisions it records (the cells each context drew or dropped)
            images[tag] = {x["f"]: (k[x["f"]], x["imm"], x["def_"]) for x in fr}
            t = m.mtotals()
            assert t["merge_async"] == want and t["merge_diff"] == 0, t
            if want:
                assert t["merge_n"] >= t["place_n"] > 0, t   # each frame's immediate list and its deferred list, queued and merged
                assert float(t["merge_ms"]) > 0, t
            else:
                assert t["merge_n"] == 0 and float(t["merge_ms"]) == 0, t
            assert t["off"] == 0 and t["place_miss"] == 0 and t["lost"] == 0, t
            assert any("model_merge_async=verify - TEST ONLY" in ln for ln in m.lines()) == (want == 2)
            assert any("model_merge_async=0 - the model records" in ln for ln in m.lines()) == (pub == "1" and merge == "0")
            assert not [ln for ln in m.lines() if "model_filter: LOUD" in ln], [ln for ln in m.lines() if "LOUD" in ln]
        finally:
            r.stop()
    # A warm-up frame (before `first`) may take other draw decisions from run to run, whatever the keys (the warm-up's
    # timing, cause not investigated; 2026-11-29: frame 1 of --defer-early dropped three cells in two of the four runs, one
    # with each merge); such a frame records other draws and is not compared. Every frame from `first` on takes the same
    # decisions in every run, and every frame with the same decisions must have the same image.
    base = images["p0_md"]
    for tag, im in images.items():
        assert set(im) == set(base), (tag, sorted(im), sorted(base))
        same = [f for f in im if im[f][1:] == base[f][1:]]
        assert all(f in same for f in im if f >= first), (tag, {f: (im[f][1:], base[f][1:]) for f in im if f not in same})
        diff = {f: (im[f][0], base[f][0]) for f in same if im[f][0] != base[f][0]}
        assert not diff, (tag, diff)


def test_merge_self_test(mf):
    """Ticket 0876 step 2, model_merge_selftest=1 (TEST ONLY): synthetic frames with many lists and up to thousands of
    distinct constants (the hash table grows, a cleared frame rebuilds it) merged with the linear dedup and with the hash
    table are equal byte for byte."""
    mf.run.set_ini(model_merge_selftest="1")
    mf.go("--frames", "3", "--word", "0:6")
    st = [ln for ln in mf.lines() if "merge self-test" in ln]
    assert len(st) == 1 and "the frames are equal" in st[0] and "LOUD" not in st[0], st
    n = re.search(r"(\d+) lists in 8 frames, up to (\d+) constants a frame, table up to (\d+) slots", st[0])
    assert n and int(n.group(1)) > 300 and int(n.group(2)) > 3000 and int(n.group(3)) >= 2 * int(n.group(2)), st


def test_kill_switch_hook_models(mf):
    mf.run.set_ini(hook_models="0")
    mf.go("--frames", "6", "--word", "0:6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_NO_HOOKS), cannot(R_NO_HOOKS)) for x in fr[3:]), [hex(x["fs2"]) for x in fr]
    assert any(re.search(r"\bhooks: .*\bmodels=0\b", ln) for ln in mf.lines())
    t = mf.mtotals()
    assert t["buf_init"] == 0 and t["tex_init"] == 0, t


@pytest.mark.parametrize("where", ["draw", "map", "create", "present", "execute"])
def test_fault_in_a_model_detour(mf, where):
    """One access violation in a model path: LOUD once, both filters off (every draw passes), the composite goes on."""
    mf.go("--frames", "7", "--word", "0:7", env={"VPSHELL_MODEL_FILTER_FAULT": where})
    loud = [ln for ln in mf.lines() if "unit_filter: LOUD: EXCEPTION" in ln]
    assert len(loud) == 1, [ln for ln in mf.lines() if "LOUD" in ln]
    fr = mf.mframes()
    assert fr[-1]["imm"] == ALL_P and fr[-1]["def_"] == ALL_P, fr
    assert fr[-1]["fs2"] == fs2(cannot(R_EXCEPTION), cannot(R_EXCEPTION)), hex(fr[-1]["fs2"])
    assert mf.uframes()[-1]["imm"] == "P" * 12 and mf.uframes()[-1]["fstate"] == cannot(R_EXCEPTION)
    rows = shellrun.stats(mf.lines())
    assert rows and not any(r["disabled"] for r in rows)


def test_partial_test_table_refused(mf, mtable):
    mf.go("--frames", "4", "--word", "0:7", table=mtable[1])
    assert any("TEST TABLE" in ln and "REFUSED" in ln and "give all of 12..21" in ln for ln in mf.lines())
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr) and fr[-1]["fs2"] == fs2(cannot(R_TABLE_REFUSED), cannot(R_TABLE_REFUSED)), fr


# ---------------------------------------------------------------------------------------------------------------------
# Path 2 for the model programs (the fake EXE image holds their create sites)
# ---------------------------------------------------------------------------------------------------------------------
def test_path2_resolves_the_model_programs(mf):
    mf.go("--frames", "6", "--fake-exe", "--word", "0:7")
    assert any("model_filter: path 2: 10 of 10 programs resolved" in ln for ln in mf.lines())
    assert any("unit_filter: path 2: 12 of 12 programs resolved" in ln for ln in mf.lines())
    check_drops(mf.mframes(), 6, 3)
    t = mf.mtotals()
    assert t["path2"] == "resolved" and all(v["resolved"] == 1 and v["created"] == 0 for v in t["progs"].values()), t


@pytest.mark.parametrize("bad", ["mblob", "mstore"])
def test_path2_model_refusal_keeps_the_units(mf, bad):
    mf.go("--frames", "6", "--fake-exe", "--fake-bad", bad, "--word", "0:7")
    ref = [ln for ln in mf.lines() if "model_filter: path 2 REFUSED" in ln]
    assert len(ref) == 1, ref
    assert any("unit_filter: path 2: 12 of 12 programs resolved" in ln for ln in mf.lines())
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert fr[-1]["fs2"] == fs2(cannot(R_PATH2_REFUSED), cannot(R_PATH2_REFUSED)), hex(fr[-1]["fs2"])
    loud = [ln for ln in mf.lines() if "model_filter: LOUD" in ln]
    assert len(loud) == 2 and all("path 2 REFUSED" in ln for ln in loud), loud
    assert all(x["imm"] == UNITS_DROPPED for x in mf.uframes() if x["f"] >= 1)


def test_path2_shared_pattern_refuses_both(mf):
    mf.go("--frames", "5", "--fake-exe", "--fake-bad", "level", "--word", "0:7")
    assert any("model_filter: path 2 REFUSED" in ln for ln in mf.lines())
    assert any("unit_filter: path 2 REFUSED" in ln for ln in mf.lines())
    assert all(x["imm"] == ALL_P for x in mf.mframes())


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0719: the cached map (model_map_cache; unit_filter.cpp g_mapCache). A WRITE_DISCARD map of a DYNAMIC buffer that
# is not a constant buffer (here the instance stream, the skinned ids and the palette) gets a staging of ordinary memory;
# its Unmap forwards the pages written. The host's --map-check reads each buffer back from the driver after the frame's
# command list ran and compares it with what it wrote; the reader checks the records as everywhere above.
# ---------------------------------------------------------------------------------------------------------------------
MAP_MODES = {
    "whole": [],
    "split": ["--map-mode", "split", "--minst", "200"],   # WRITE_DISCARD of the first half, WRITE_NO_OVERWRITE of the rest
    "noover": ["--map-mode", "noover"],                   # initial data, only WRITE_NO_OVERWRITE: the direct path always
    "pad": ["--map-pad", "65536"],                        # 64 KB past the copy's mark, written every frame: forwarded too
    "def": ["--map-def"],                                 # the deferred context's own WRITE_DISCARD maps
}


def map_lines(mf):
    out = []
    for ln in mf.run.log_lines("host"):
        m = re.search(r"\] B (\d+) inst=(\S+) ids=(\S+) pal=(\S+)(?: cb1=(\S+))?$", ln)   # ticket 0925: cb1
        if m:
            out.append(dict(f=int(m.group(1)), inst=m.group(2), ids=m.group(3), pal=m.group(4), cb1=m.group(5)))
    return out


@pytest.mark.parametrize("cache", ["0", "1", "verify"])
@pytest.mark.parametrize("mode", list(MAP_MODES))
def test_map_cache_keeps_buffers_and_records(mf, cache, mode):
    """Every key value and map pattern: the driver's buffers hold exactly what the host wrote (every frame), the drops
    and records are those of the direct path, and the counters say which path each map took."""
    mf.run.set_ini(model_map_cache=cache)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["map_cache"] == {"0": 0, "1": 1, "verify": 2}[cache], t
    assert t["stage_fail"] == 0 and t["ww_fail"] == 0 and t["om_full"] == 0, t
    if cache == "0":
        assert t["map_cached"] == 0 and t["fwd_kb"] == 0 and t["stage_kb"] == 0 and t["map_direct"] > 0, t
        assert any("model_filter: model_map_cache=0" in ln for ln in mf.lines())
    else:
        assert t["map_cached"] > 0 and t["fwd_kb"] > 0 and t["stage_kb"] >= 64, t
    if cache == "verify":
        assert t["verify_kb"] > 0 and t["verify_bad"] == 0 and t["late_pages"] == 0, t
        assert t["rec_diff"] == 0 and "rec_kb" in t, t   # every record read equals the direct path's copy
        assert any("model_map_cache=verify - TEST ONLY" in ln for ln in mf.lines())
    if mode in ("split", "noover"):
        assert t["map_direct"] > 0, t   # the WRITE_NO_OVERWRITE maps
    if mode == "pad" and cache != "0":
        assert t["fwd_kb"] >= 4 * 64, t   # the pad's 64 KB in every cached frame (the copy's mark stays below it)


def test_map_cache_constant_buffers_stay_direct(mf):
    """cb0 (mapped per single draw on both contexts) and cb1 are constant buffers: never cached (the driver gives them
    cached memory already), so with the default key the direct maps outnumber the cached ones here."""
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    t = mf.mtotals()
    assert t["map_cache"] == 1 and t["map_cached"] > 0 and t["map_direct"] > t["map_cached"], t
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in map_lines(mf))


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0925: no CPU read of driver memory in the model capture (model_capture_staging; unit_filter.cpp g_capStage, the
# proxy's VPSHELL_MODEL_CAPTURE_STAGING from VP64Options.ini [Performance] ModelCaptureStaging). (a) a constant buffer's
# WRITE_DISCARD map on write-combined memory gets a cached staging forwarded whole at Unmap; (b) a cached map's tail is
# forwarded from the staging instead of read. The stand-in's adapter gives cached constant buffers, so (a) is driven by
# the Wine stub (model_direct_wine=1: every buffer counts as write-combined, as under Wine/Proton). The bytes the host wrote
# must reach the driver (--map-check, cb1 included), the records must check, and with model_map_cache=verify every
# forward is read back (verify_bad) and every record read equals the driver's bytes after the forward (rec_diff).
# ---------------------------------------------------------------------------------------------------------------------
def staging_case(mf, mode, cache="verify", stage="1", wine="1"):
    kv = dict(model_map_cache=cache, model_capture_staging=stage)
    if wine is not None:
        kv["model_direct_wine"] = wine
    mf.run.set_ini(**kv)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" and x["cb1"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["stage_fail"] == 0 and t["ww_fail"] == 0 and t["om_full"] == 0 and t["map_cb"] > 0, t
    if cache == "verify":
        assert t["verify_bad"] == 0 and t["rec_diff"] == 0 and t["late_pages"] == 0 and t["verify_kb"] > 0, t
    return t


def test_capture_staging_on_by_default(mf):
    """Ticket 0980 (D340): unset (empty, as a compositor without the proxy's variable and without the key in its ini) =
    on: the tail forwarded from the staging, nothing read back for it; this adapter's constant buffers are cached, so none
    is staged unless VirtualQuery flags one; one line names the key in force."""
    mf.run.set_ini(model_map_cache="1", model_capture_staging="")
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES["split"])
    check_drops(mf.mframes(), 6, 3)
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 1 and t["map_cb"] > 0 and t["stage_fail"] == 0, t
    assert t["tail_fwd_kb"] > 0 and t["tail_kb"] == 0 and t["map_noover"] > 0, t
    flagged = [x for x in mf.lines() if "model_filter: direct maps: the first write-combined/uncached one" in x]
    if not flagged:
        assert t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    ln = [x for x in mf.lines() if "model_filter: model_capture_staging=1" in x]
    assert len(ln) == 1 and "CONFIG ERROR" not in "".join(mf.lines()), ln


def test_capture_staging_off_when_set_0(mf):
    """Key 0 (a player's ModelCaptureStaging = 0): nothing staged, nothing forwarded from the staging, the tail read as
    before 0925; the counters still say how many constant-buffer and WRITE_NO_OVERWRITE maps the copy saw."""
    mf.run.set_ini(model_map_cache="1", model_capture_staging="0")
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES["split"])
    check_drops(mf.mframes(), 6, 3)
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 0 and t["map_cb"] > 0 and t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    assert t["tail_fwd_kb"] == 0 and t["tail_kb"] > 0 and t["map_noover"] > 0, t
    assert not any("model_capture_staging" in ln for ln in mf.lines())


@pytest.mark.parametrize("cache", ["1", "verify"])
@pytest.mark.parametrize("mode", list(MAP_MODES))
def test_capture_staging_under_wine_keeps_buffers_and_records(mf, cache, mode):
    """Key on, every buffer write-combined (the Wine stub): every constant-buffer WRITE_DISCARD map is staged and forwarded
    whole (cb0 per draw on both contexts, cb1 per frame), the tail is forwarded instead of read, nothing else changes."""
    t = staging_case(mf, mode, cache)
    assert t["capture_staging"] == 1 and t["map_cb_staged"] == t["map_cb"], t
    assert t["cb_fwd_kb"] * 1024 >= t["map_cb"] * 256 - 1024, t   # whole buffers: 256 B (cb0) or 352 B (cb1) a map
    assert t["tail_kb"] == 0, t   # nothing read back from the driver's memory for a tail
    if mode == "split":
        assert t["tail_fwd_kb"] > 0, t   # the WRITE_DISCARD half's unwritten pages below the draws' mark
    if mode in ("split", "noover"):
        assert t["map_noover"] > 0 and t["map_direct"] > 0, t   # WRITE_NO_OVERWRITE stays direct
    assert t["map_direct"] == t["map_noover"], t   # every other map of interest is cached or staged
    ln = [x for x in mf.lines() if "model_filter: model_capture_staging=1" in x]
    assert len(ln) == 1 and "(under Wine/Proton: every one)" in ln[0], ln


@pytest.mark.parametrize("mode", ["whole", "split"])
def test_capture_staging_on_windows_cached_constant_buffers_stay_direct(mf, mode):
    """Key on, the Wine probe stubbed to Windows: constant buffers that VirtualQuery does not flag (this adapter's) stay on
    the direct path; the tail is still forwarded from the staging (part b does not depend on the memory kind)."""
    t = staging_case(mf, mode, "verify", "1", "0")
    flagged = [x for x in mf.lines() if "model_filter: direct maps: the first write-combined/uncached one" in x]
    if not flagged:
        assert t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    assert t["tail_kb"] == 0 and (mode != "split" or t["tail_fwd_kb"] > 0), t


def test_capture_staging_off_matches_on_records(mf):
    """Key 0 under the Wine stub: 0943's route (streaming reads of every direct map), nothing staged."""
    t = staging_case(mf, "split", "verify", "0")
    assert t["capture_staging"] == 0 and t["map_cb_staged"] == 0 and t["tail_fwd_kb"] == 0 and t["tail_kb"] > 0, t


def test_capture_staging_needs_map_cache(mf):
    """Key on with model_map_cache=0: every map direct, one line says the key has no effect."""
    mf.run.set_ini(model_map_cache="0", model_capture_staging="1", model_direct_wine="1")
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 0 and t["map_cb_staged"] == 0 and t["map_cached"] == 0 and t["cb_fwd_kb"] == 0, t
    assert any("model_capture_staging=1 has no effect: model_map_cache=0" in ln for ln in mf.lines())


def test_capture_staging_bad_value(mf):
    """A value that is not 0 or 1: a CONFIG ERROR line and the default, 1 since ticket 0980 (D340): under the Wine stub
    every constant-buffer map staged."""
    mf.run.set_ini(model_capture_staging="yes", model_direct_wine="1")
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 1 and t["map_cb"] > 0 and t["map_cb_staged"] == t["map_cb"], t
    assert any("CONFIG ERROR model_capture_staging='yes' (0 or 1): 1" in ln for ln in mf.lines())


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 5234 (fork #52, an AMD one-frame flicker): the TEST ONLY key model_palette_route (unit_filter.cpp g_palRoute;
# research/05-graphics-composition/unit-draw-filter.md section 8). direct: the skinned draws' palette (the buffer bound at VS
# t27) is never handed a staging and nothing is written into the driver's memory for it (the GPU gets the host's own bytes);
# the copy reads the mapped memory. exe: skinned draws are not tapped (cells 3 and 4 pass, no record). Every other buffer
# and class as without the key.
# ---------------------------------------------------------------------------------------------------------------------
def palette_totals(mf):
    got = [re.search(r"modelfilter palette totals: route=(\w+) pal_direct_maps=(\d+) pal_exe=(\d+)", ln) for ln in mf.lines()]
    got = [m for m in got if m]
    return (got[-1].group(1), int(got[-1].group(2)), int(got[-1].group(3))) if got else None


SKINNED_CELLS = (3, 4)


def expect_exe(bits):
    """expect(bits) with the skinned cells passed (model_palette_route=exe)."""
    return "".join("P" if i in SKINNED_CELLS else c for i, c in enumerate(expect(bits)))


@pytest.mark.parametrize("cache", ["1", "verify"])
@pytest.mark.parametrize("mode", ["whole", "split", "pad", "def"])
def test_palette_route_direct_keeps_buffers_and_records(mf, cache, mode):
    """direct: the drops and records as with the staging (the default), the driver's buffers hold what the host wrote; the
    palette's WRITE_DISCARD maps are counted as its own and none of them is cached, the other dynamic buffers still are."""
    mf.run.set_ini(model_map_cache=cache, model_palette_route="direct")
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["stage_fail"] == 0 and t["ww_fail"] == 0 and t["place_miss"] == 0 and t["map_cached"] > 0, t
    route, direct_maps, exe = palette_totals(mf)
    assert route == "direct" and direct_maps > 0 and exe == 0, (route, direct_maps, exe)
    assert t["map_direct"] >= direct_maps and t["direct_kb"] > 0, t   # the palette copied from the mapped memory
    if cache == "verify":
        assert t["verify_bad"] == 0 and t["rec_diff"] == 0 and t["late_pages"] == 0, t
    ln = [x for x in mf.lines() if "model_filter: model_palette_route=direct - TEST ONLY" in x]
    assert len(ln) == 1 and "CONFIG ERROR" not in "".join(mf.lines()), ln


def test_palette_route_staging_is_the_default(mf):
    """Key unset or 'staging': no palette line, no route line, the palette's maps cached as every DYNAMIC buffer's."""
    mf.run.set_ini(model_map_cache="1", model_palette_route="staging")
    mf.go("--frames", "8", "--word", "0:6", "--map-check")
    check_drops(mf.mframes(), 6, 3)
    assert all(x["pal"] == "ok" for x in map_lines(mf))
    assert palette_totals(mf) is None
    assert not any("model_palette_route" in ln for ln in mf.lines())
    assert mf.mtotals()["map_cached"] > 0


@pytest.mark.parametrize("word", [CITIES, LANDMARKS, CITIES | LANDMARKS])
def test_palette_route_exe_passes_the_skinned_cells(mf, word):
    """exe: the skinned cells (3 landmarks, 4 cities) are passed on both contexts, the others drop as without the key, every
    record checks; the skinned draws are counted, nothing of the palette is mapped through the capture."""
    mf.run.set_ini(model_palette_route="exe")
    mf.go("--frames", "8", "--word", "0:%d" % word, "--map-check")
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(8))
    for x in fr:
        for got in (x["imm"], x["def_"]):
            if x["f"] >= 3:
                assert got == expect_exe(word), (x, expect_exe(word))
            else:
                assert warmup_ok(got, word) and got[3] == "P" and got[4] == "P", x
        if x["seq"]:
            assert x["check"] == "ok", x
    assert all(x["pal"] == "ok" for x in map_lines(mf))
    route, direct_maps, exe = palette_totals(mf)
    assert route == "exe" and exe > 0 and direct_maps == 0, (route, direct_maps, exe)
    t = mf.mtotals()
    assert t["off"] == 0 and t["seen_skinned"] > 0 and t["mismatch"] == 0 and t["place_miss"] == 0, t
    ln = [x for x in mf.lines() if "model_filter: model_palette_route=exe - TEST ONLY" in x]
    assert len(ln) == 1, ln


def skinned_totals(mf):
    got = [re.search(r"modelfilter skinned totals: mixed_ids=(\d+) mixed_pal=(\d+)", ln) for ln in mf.lines()]
    got = [m for m in got if m]
    return (int(got[-1].group(1)), int(got[-1].group(2))) if got else (0, 0)


@pytest.mark.parametrize("cache", ["0", "1"])
def test_skinned_ids_own_palette_immediate_records_the_drawn_bones(mf, cache):
    """Ticket 5234 (fork #52; unit-draw-filter.md 8.2a): the deferred context maps only the skinned ids, with ids of its own
    (2, 1, 0 where the immediate context's are 1, 0, 2); the palette stays the immediate context's. The deferred skinned cells
    drop and their records hold the bone rows of the ids THEY read (before 5234 the placement took the immediate context's
    ids: another instance's bones, the reader's 'palette rows' failure)."""
    mf.run.set_ini(model_map_cache=cache)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", "--map-def-one", "ids")
    check_drops(mf.mframes(), 6, 3)
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in map_lines(mf)), map_lines(mf)
    t = mf.mtotals()
    assert t["place_miss"] == 0 and t["mismatch"] == 0, t
    mixed_ids, mixed_pal = skinned_totals(mf)
    assert mixed_ids > 0 and mixed_pal == 0, (mixed_ids, mixed_pal)


@pytest.mark.parametrize("cache", ["0", "1"])
def test_skinned_palette_own_ids_immediate_passes(mf, cache):
    """Ticket 5234: the deferred context maps only the palette, with values of its own; the ids stay the immediate
    context's. No copy holds that draw's pair at its placement, so the deferred skinned cells pass (never a drop with
    another frame's or context's bones: before 5234 they dropped with the immediate context's palette); everything else
    drops as without the option, every record checks."""
    mf.run.set_ini(model_map_cache=cache)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", "--map-def-one", "pal")
    fr = mf.mframes()
    check_drops(fr, 6, 3, deferred=False)
    for x in fr:
        if x["f"] >= 3:
            assert x["def_"] == expect_exe(6), (x, expect_exe(6))
        else:
            assert warmup_ok(x["def_"], 6) and x["def_"][3] == "P" and x["def_"][4] == "P", x
        if x["seq"]:
            assert x["check"] == "ok", x
    assert all(x["pal"] == "ok" and x["ids"] == "ok" for x in map_lines(mf)), map_lines(mf)
    mixed_ids, mixed_pal = skinned_totals(mf)
    assert mixed_pal > 0 and mixed_ids == 0, (mixed_ids, mixed_pal)
    assert mf.mtotals()["no_shadow"] > 0


def test_skinned_both_immediate_logs_no_mixed_line(mf):
    """Without --map-def-one (both buffers the immediate context's, the EXE's form seen in the captures): no mixed case, no
    'skinned totals' line."""
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    check_drops(mf.mframes(), 6, 3)
    assert skinned_totals(mf) == (0, 0)
    assert not any("modelfilter skinned totals:" in ln for ln in mf.lines())


def test_map_def_one_refuses_a_bad_value(mf):
    """The host's own option: a value other than ids or pal is refused with exit 2 (the option parser)."""
    mf.go("--frames", "2", "--word", "0:6", "--map-def-one", "both", expect_code=2)


def test_palette_route_bad_value(mf):
    """A value that is not staging, direct, exe, drop_only or both: a CONFIG ERROR line, the default (staging), no palette
    line."""
    mf.run.set_ini(model_palette_route="copy")
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    check_drops(mf.mframes(), 6, 3)
    assert any("CONFIG ERROR model_palette_route='copy' (staging, direct, exe, drop_only or both): staging" in ln for ln in mf.lines())
    assert palette_totals(mf) is None
    assert not any("model_palette_route=" in ln and "TEST ONLY" in ln for ln in mf.lines())


# Ticket 5234 v3 (unit-draw-filter.md 8.7): the two other cells of "who draws an animated model". drop_only: the skinned
# cells the set drops are dropped and have no record (nobody draws them); both: they pass and are recorded HELD (the EXE
# and the server both draw them). Every other cell and record as without the key.
def palette_counts(mf):
    got = [re.search(r"modelfilter palette totals: route=(\w+) .* pal_drop_only=(\d+) pal_both=(\d+)", ln) for ln in mf.lines()]
    got = [m for m in got if m]
    return (got[-1].group(1), int(got[-1].group(2)), int(got[-1].group(3))) if got else None


@pytest.mark.parametrize("word", [CITIES, LANDMARKS, CITIES | LANDMARKS])
def test_palette_route_drop_only_drops_skinned_cells_unrecorded(mf, word):
    """drop_only: from frame 3 the cells are as without the key (the latched skinned cells dropped on both contexts), and
    the reader finds exactly the latched skinned cells without a DROPPED record (its count line), every other record exact."""
    mf.run.set_ini(model_palette_route="drop_only")
    mf.go("--frames", "8", "--word", "0:%d" % word, "--map-check")
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(8))
    skin = sum(1 for i in SKINNED_CELLS if CELL_BITS[i] & word)
    assert skin > 0
    for x in fr:
        if x["f"] < 3:
            assert warmup_ok(x["imm"], word) and warmup_ok(x["def_"], word), x
            continue
        assert x["imm"] == expect(word) and x["def_"] == expect(word), (x, expect(word))
        if x["seq"]:
            drops = sum(c == "D" for c in x["imm"] + x["def_"])
            assert x["check"] == "%d dropped records for %d dropped cells" % (drops - 2 * skin, drops), (x, skin)
    assert all(x["pal"] == "ok" for x in map_lines(mf))
    route, drop_only, both = palette_counts(mf)
    assert route == "drop_only" and drop_only > 0 and both == 0, (route, drop_only, both)
    assert palette_totals(mf)[2] == 0   # pal_exe
    t = mf.mtotals()
    assert t["off"] == 0 and t["mismatch"] == 0 and t["place_miss"] == 0 and t["held"] == 0, t
    assert t["dropped_landmarks" if word & LANDMARKS else "dropped_cities"] > 0, t
    ln = [x for x in mf.lines() if "model_filter: model_palette_route=drop_only - TEST ONLY" in x]
    assert len(ln) == 1, ln


@pytest.mark.parametrize("word", [CITIES, LANDMARKS, CITIES | LANDMARKS])
def test_palette_route_both_passes_skinned_cells_recorded_held(mf, word):
    """both: from frame 3 the latched skinned cells pass on both contexts (the others drop as without the key), each
    frame's tap holds one HELD record per such cell and context (the host's H line), and every record checks."""
    mf.run.set_ini(model_palette_route="both")
    mf.go("--frames", "8", "--word", "0:%d" % word, "--map-check")
    fr, h = mf.mframes(), hframes(mf)
    assert [x["f"] for x in fr] == list(range(8))
    skin = sum(1 for i in SKINNED_CELLS if CELL_BITS[i] & word)
    for x in fr:
        for got in (x["imm"], x["def_"]):
            if x["f"] >= 3:
                assert got == expect_exe(word), (x, expect_exe(word))
            else:
                assert warmup_ok(got, word) and got[3] == "P" and got[4] == "P", x
        if x["seq"]:
            assert x["check"] == "ok", x
    assert h and max(h.values()) == 2 * skin and all(v in (0, 2 * skin) for v in h.values()), (h, skin)
    assert all(h.get(f, 0) == 2 * skin for f in range(4, 8)), (h, skin)
    route, drop_only, both = palette_counts(mf)
    assert route == "both" and both > 0 and drop_only == 0, (route, drop_only, both)
    t = mf.mtotals()
    assert t["off"] == 0 and t["mismatch"] == 0 and t["place_miss"] == 0 and t["held"] == both, (t, both)
    ln = [x for x in mf.lines() if "model_filter: model_palette_route=both - TEST ONLY" in x]
    assert len(ln) == 1, ln


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0788: the one-frame hold of a newly droppable key (research/05-graphics-composition/lategame-model-flash.md).
# The server draws frame P from the tap of Present P-1; a draw passed in frame P-1 and dropped in frame P was drawn by
# nobody in P. So the first frame a key is droppable its draws pass once more and are recorded HELD (the server draws
# that record in the next frame); they are dropped from the frame after on.
# ---------------------------------------------------------------------------------------------------------------------
LATCHED6 = [i for i, b in enumerate(CELL_BITS) if b & (CITIES | LANDMARKS)]


def hframes(mf):
    """Per frame: the HELD records of the frame's tap (the host's "H" line)."""
    out = {}
    for ln in mf.run.log_lines("host"):
        m = re.search(r"\] H (\d+) nheld=(\d+)", ln)
        if m:
            out[int(m.group(1))] = int(m.group(2))
    return out


def first_d(fr):
    """Per (context, cell): the first frame the cell was dropped in, or None."""
    return {(ctx, i): next((x["f"] for x in fr if x[ctx][i] == "D"), None) for ctx in ("imm", "def_") for i in range(9)}


def test_hold_delays_each_newly_droppable_key_one_frame(mf):
    """Hold on (the product's default): each key's draws are recorded HELD exactly once (both contexts, in the frame
    before their first drop), no cell is dropped in the frame its key is held, every DROPPED record still matches a
    dropped cell (the reader's check)."""
    mf.go("--frames", "9", "--word", "0:6", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    check_drops(fr, 6, 4)
    fd = first_d(fr)
    assert all(fd[(c, i)] is not None for c in ("imm", "def_") for i in LATCHED6), fd
    assert all(fd[(c, i)] is None for c in ("imm", "def_") for i in range(9) if i not in LATCHED6), fd
    assert sum(h.values()) == 2 * len(LATCHED6), h
    for c in ("imm", "def_"):
        for i in LATCHED6:
            assert h.get(fd[(c, i)] - 1, 0) > 0, (c, i, fd, h)
    t = mf.mtotals()
    assert t["held"] == 2 * len(LATCHED6) and t["mismatch"] == 0 and t["place_miss"] == 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]


def test_hold_against_the_old_rule(tmp_path, hidden_desktop, built, mtable):
    """The same run with C5_SHELL_MODEL_HOLD=0 (the diagnostic switch): each cell's first drop is exactly one frame earlier, no record is HELD,
    the counter stays 0 and the log names the test key."""
    first = {}
    for hold in (True, False):
        r = shellrun.Run(tmp_path / ("h%d" % hold), hidden_desktop, "mfhold%d" % hold)
        try:
            m = Mf(r, mtable[0])
            m.go("--frames", "9", "--word", "0:6", hold=hold)
            first[hold] = first_d(m.mframes())
            if not hold:
                assert sum(hframes(m).values()) == 0 and m.mtotals()["held"] == 0
                assert any("C5_SHELL_MODEL_HOLD=0 - DIAGNOSTIC" in ln for ln in m.lines())
            else:
                assert not any("C5_SHELL_MODEL_HOLD" in ln for ln in m.lines())
        finally:
            r.stop()
    for k, v in first[False].items():
        assert (first[True][k] is None) == (v is None), (k, first)
        if v is not None:
            assert first[True][k] == v + 1, (k, first)


def test_hold_again_after_the_bits_were_cleared(mf):
    """Cleared at frame 5 and latched again at frame 9: the keys were not droppable in the frames between, so each is held
    once more before its drops start again (two holds per key in the run)."""
    mf.go("--frames", "15", "--word", "0:6", "--word", "5:0", "--word", "9:6", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    assert sum(h.values()) == 4 * len(LATCHED6), h
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr if 6 <= x["f"] <= 10), fr
    assert any(x["imm"] == expect(6) for x in fr if x["f"] >= 11), fr
    # frames whose tap is new (while the bits are clear nothing is tapped and the host reads the last tap again)
    new = [x for i, x in enumerate(fr) if x["seq"] and (i == 0 or x["seq"] != fr[i - 1]["seq"])]
    assert len(new) >= 10 and all(x["check"] == "ok" for x in new), [(x["f"], x["seq"], x["check"]) for x in new if x["check"] != "ok"]


def test_hold_when_the_identity_set_arrives(mf):
    """The set published at frame 4 (no drops before): the first frame the keys are in the set they are held, so the drops
    start one frame later than in test_identity_set_late."""
    mf.go("--frames", "10", "--word", "0:6", "--set-at", "4", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    assert all(x["imm"] == ALL_P for x in fr if x["f"] <= 5), fr
    assert all(x["imm"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 7), fr
    assert sum(h.values()) == 2 * len(LATCHED6), h
