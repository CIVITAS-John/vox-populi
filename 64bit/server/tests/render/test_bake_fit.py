"""Ticket 0703: idle bakes fitted between cameras (ResidencySourceConfig::bakeFit, C5_RENDER_BAKE_FIT; research/05-graphics-
composition/terrain-bake-residency.md 8). While the camera moves, an idle() slice starts a bake only when it is expected
to end before the next camera, so a camera seldom finds the render thread inside an idle bake; a bake that does not fit
waits, and one is admitted at the latest 250 ms after the last admitted slice. Off by default (mode 0, after the A/B of
2026-11-23); the cases of the fit set C5_RENDER_BAKE_FIT=1.

The rig of test_bake_yield.py (render_host_test.exe = the render objects server.exe links; fake composite on a hidden
desktop; the stand-in baker slowed by render_test_bake_cpu_ms). The cameras look away from the map, so every bake is an
idle() one. Every negative case checks the outputs and the exit code.

Ticket 0882 (terrain-bake-residency.md 10): from a load's first drawn frame to its bake-ahead's end every idle slice is
fitted (as mode 2) by default (C5_RENDER_POST_LOAD_FIT, 0 off, 1 the default, 2 the fit only). These rigs bake only the
bake-ahead, so 0703's cases run with it at 0 (an autouse fixture) and the test_post_load_* cases test the period.
"""
import json
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

import pytest

import camblock
import renderfx as fx

BAKE_MS = 8.0       # one stand-in bake
BUDGET_MS = 100.0   # one idle slice may hold the thread this long without the yield or the fit
AWAY = 50000.0      # camera x far off the map (6 x 6 plots = 384 units)


@pytest.fixture
def rig(tmp_path, hidden_desktop, built, exe, request):
    r = fx.Rig(tmp_path, hidden_desktop, built, exe, request.node.name[:28].replace("[", "_").replace("]", ""))
    yield r
    r.close()


PLF = "C5_RENDER_POST_LOAD_FIT"   # ticket 0882: the post-load bake-ahead's fit (default 1)


@pytest.fixture(autouse=True)
def plf_env(monkeypatch, request):
    """Ticket 0882: the post-load period fits every slice of a load's bake-ahead (these rigs bake only the bake-ahead), so
    0703's cases run with it off (0, the slices before 0882) and the 0882 cases (named test_post_load_*) set it themselves."""
    if not request.node.name.startswith("test_post_load"):
        monkeypatch.setenv(PLF, "0")
    else:
        monkeypatch.delenv(PLF, raising=False)


@pytest.fixture
def fit_env():
    """Sets C5_RENDER_BAKE_FIT for the host started in the test (inherited), restored after."""
    old = os.environ.get("C5_RENDER_BAKE_FIT")

    def put(v):
        if v is None:
            os.environ.pop("C5_RENDER_BAKE_FIT", None)
        else:
            os.environ["C5_RENDER_BAKE_FIT"] = v
    yield put
    put(old)


def fit_lines(text):
    """The 'residency fit 1s:' lines as dicts: the per-second part, and the totals after '| tot' as 'tot_<name>'."""
    out = []
    for ln in text.splitlines():
        if "residency fit 1s:" not in ln:
            continue
        head, _, tot = ln.partition("| tot")
        d = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", head)}
        d.update({"tot_" + k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", tot)})
        out.append(d)
    return out


class Cameras:
    """Writes a camera every 1/hz s on a thread; moving: the pan changes with each frame (the residency's moving test is a
    changed view matrix), else the same view every frame. gap_max_ms: the longest time between two camera writes (ticket
    0839, as test_bake_yield.py's since 0496: the load on the machine can starve this writer for longer than its period)."""

    def __init__(self, rig, hz, moving):
        self.rig, self.hz, self.moving = rig, hz, moving
        self.gap_max_ms = 0.0
        self.stop = threading.Event()
        self.th = threading.Thread(target=self.run, daemon=True)

    def run(self):
        f = 2
        t_last = time.perf_counter()
        while not self.stop.is_set():
            self.rig.sec.write_camera(fx.synth_camera(frame=f, pan=AWAY + (f % 7 if self.moving else 0)))
            now = time.perf_counter()
            self.gap_max_ms = max(self.gap_max_ms, (now - t_last) * 1000.0)
            t_last = now
            f += 1
            time.sleep(1.0 / self.hz)

    def __enter__(self):
        self.th.start()
        return self

    def __exit__(self, *a):
        self.stop.set()
        self.th.join(5)


# ticket 5579: the camera writer of SteadyCameras, a process of its own (python -I -c WRITER <paths> <section> <seq> <hz>
# <moving> <stop event> <out>). It writes camera k at t0 + k / hz on the QPC clock (time.perf_counter), sleeping to 2 ms
# before the deadline and spinning the rest, at HIGH_PRIORITY_CLASS and THREAD_PRIORITY_TIME_CRITICAL (no rights needed).
# A camera written more than SLIP_MS after its slot (the OS held the writer: 4.4 and 9.2 ms once each in 56 solo runs of
# 5579's rate sweep, 2026-12-15) re-anchors the clock, the next camera a full period after it: a slip lengthens one gap
# (a frame hitch, which the fit absorbs: the bakes end before the late camera) and never shortens the next. It prints
# "ready" after its first camera and, at the stop event, writes its record as JSON: every camera's lateness against its
# slot, the gaps, the re-anchors (slips) and its last seq. Ticket 5608: also each camera's QPC count read just after its
# block was written (its arrival, on the host's clock: the host's "pass long:" lines carry qpc0 / qpc1 in the same
# counts) and the counter's frequency, so server/evidence/5608/replay_5608.py can set the fit's decisions against them.
# Ticket 5831: argv 8 = "<stamp>,<hz2>,<event>": stamp 1 = each block carries readQpc, the QPC count read just before it is
# written, as the composite stamps its read; hz2 and event: from the moment that event is set the cameras come at hz2.
WRITER = r'''
import ctypes, json, struct, sys, time
from ctypes import wintypes
sys.path[:0] = sys.argv[1].split(";")
import renderfx as fx
import camblock
section, seq, hz, moving, stop_name, out = sys.argv[2], int(sys.argv[3]), float(sys.argv[4]), sys.argv[5] == "1", sys.argv[6], sys.argv[7]
k = ctypes.WinDLL("kernel32", use_last_error=True)
k.GetCurrentProcess.restype = wintypes.HANDLE
k.GetCurrentThread.restype = wintypes.HANDLE
k.SetPriorityClass.argtypes = [wintypes.HANDLE, wintypes.DWORD]
k.SetThreadPriority.argtypes = [wintypes.HANDLE, ctypes.c_int]
k.OpenEventW.restype = wintypes.HANDLE
k.OpenEventW.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.LPCWSTR]
k.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
k.QueryPerformanceCounter.argtypes = [ctypes.POINTER(ctypes.c_int64)]
k.QueryPerformanceFrequency.argtypes = [ctypes.POINTER(ctypes.c_int64)]
q, qf = ctypes.c_int64(), ctypes.c_int64()
k.QueryPerformanceFrequency(ctypes.byref(qf))
prio = [bool(k.SetPriorityClass(k.GetCurrentProcess(), 0x80)), bool(k.SetThreadPriority(k.GetCurrentThread(), 15))]
stop = k.OpenEventW(0x00100000, False, stop_name)   # SYNCHRONIZE
assert stop, ctypes.get_last_error()
sec = camblock.Section(section)
sec.seq = seq
cams = [fx.synth_camera(frame=1, pan=fx_pan) for fx_pan in sys.argv[9:]]
period = 1.0 / hz
stamp, hz2, switch_name, follow_ms, switch_after = (sys.argv[8].split(",") + ["", ""])[:5]
stamp, switch = stamp == "1", None
if switch_name:
    switch = k.OpenEventW(0x00100000, False, switch_name)
    assert switch, ctypes.get_last_error()
# ticket 5896: follow_ms > 0: a camera is written only after the host published a frame later than the last camera, and
# follow_ms after that publish (VPShellHeader frameCounter / frameQpc, offsets 296 / 304), so that no camera comes while the
# host draws; switch_after > 0: the hz2 period begins once the host has published that many frames after the switch event
follow = float(follow_ms or 0) * qf.value / 1000.0
switch_after, switch_seen = int(switch_after or 0), None
FOLLOW_MAX_S = 0.25   # no publish so long after the deadline (a held frame before the first draw): written anyway
def published():
    return struct.unpack("<qq", sec.read(296, 16))
SLIP_S = 0.002   # SLIP_MS
late, writes, arrivals, anchors, f = [], [], [], 0, 2
unfollowed, switched_at, stopped = [], None, False
deadline = time.perf_counter()
while not stopped and k.WaitForSingleObject(stop, 0) != 0:
    rem = deadline - time.perf_counter()
    if rem > 0.0025:
        time.sleep(rem - 0.002)   # a sleep woke 4.4 ms late once with 1 ms (5579's rate sweep, 2026-12-15)
    while time.perf_counter() < deadline:
        pass
    if follow and arrivals:
        give_up = time.perf_counter() + FOLLOW_MAX_S
        while True:
            if k.WaitForSingleObject(stop, 0) == 0:   # an auto-reset event: this wait took the signal
                stopped = True
                break
            k.QueryPerformanceCounter(ctypes.byref(q))
            pub = published()[1]
            if pub > arrivals[-1] and q.value >= pub + follow:
                break
            if time.perf_counter() >= give_up:
                unfollowed.append(f)
                break
        if stopped:
            break
    if switch and k.WaitForSingleObject(switch, 0) == 0:
        if not switch_after:
            period, switch = 1.0 / float(hz2), None
        elif switch_seen is None:
            switch_seen = published()[0]
    if switch and switch_seen is not None and published()[0] - switch_seen >= switch_after:
        period, switch, switched_at = 1.0 / float(hz2), None, f
    c = dict(cams[f % len(cams)] if moving else cams[0], frameStamp=f, presentCount=f)
    if stamp:
        k.QueryPerformanceCounter(ctypes.byref(q))
        c["readQpc"] = q.value
    now = time.perf_counter()
    sec.write_camera(c)
    k.QueryPerformanceCounter(ctypes.byref(q))
    arrivals.append(q.value)
    late.append((now - deadline) * 1000.0)
    writes.append(now)
    if f == 2:
        print("ready", flush=True)
    f += 1
    if now - deadline > SLIP_S:
        deadline = now + period   # the next camera a full period after this late one
        anchors += 1
    else:
        deadline += period
gaps = [(b - a) * 1000.0 for a, b in zip(writes, writes[1:])]
json.dump({"n": len(writes), "late_ms": late, "gaps_ms": gaps, "reanchors": anchors, "seq": sec.seq, "prio": prio,
           "arrival_qpc": arrivals, "qpc_freq": qf.value, "unfollowed": unfollowed, "switched_at": switched_at}, open(out, "w"))
'''


# ticket 5579: the most a SteadyCameras gap may be shorter than the period: WRITER's re-anchor bound (SLIP_S, 2 ms), so a
# camera late by L <= 2 ms shortens the next gap by L and a later one shortens none. At FIT_HZ the fitted slice's two bakes
# end about 16 + 1.5 ms after the host's ready, 22.7 ms apart, so a gap 2 ms short moves no yield
CLOCK_SLACK_MS = 2.0
# ticket 5579: the camera rate of the post-load case. 40 Hz (25.0 ms) was the fit's knife edge with the stand-in's 8-ms
# bakes: the fit's window runs from the host's ready (after it saw the camera and drew), so it admits three bakes (starts
# at 0, 8 and 16 ms, before 25 - 0.3 - 8) that end at 24 ms plus the ready's lag (about 1 ms: the poll, the draw, the
# bakes' own overhead) after the camera came, the next camera's time; with an exact clock a slice that met a camera starts
# its successor late by that lag again, a phase lock (13 of 13 slices yielded once). Python's time.sleep cameras (25.4-27
# ms) sat beside the edge by luck and fell on it under load. 44 Hz (22.7 ms): two bakes (a third would start at 16 ms,
# past 22.7 - 0.3 - 8 = 14.4), ending 6.7 ms before the next camera; the rate sweep of 2026-12-15 (5579, 8 runs a rate)
# had 2-4 yields, the legacy slices', at 36, 38, 39, 41, 42 and 44 Hz and from 2 of 17 to 11 of 13 at 40 Hz
FIT_HZ = 44.0


class SteadyCameras:
    """Ticket 5579: Cameras' cameras from a process of its own on a fixed QPC schedule (WRITER), so that neither the
    pytest process (its GIL: the main thread's log polls, a garbage collection, a thread the OS took off the CPU while
    holding it) nor a loaded machine (the writer runs at TIME_CRITICAL in HIGH_PRIORITY_CLASS) moves the cameras the host
    sees. The record (late_ms, gaps_ms, reanchors) is the rig's clock as it was: check() fails a run with a gap shorter
    than the period by more than its slack, naming the rig, so a short gap is never read as the fit's result."""

    def __init__(self, rig, hz, moving, stamp=False, hz2=None, follow_ms=0, switch_after=0):
        self.rig, self.hz, self.moving = rig, hz, moving
        self.stamp, self.hz2, self.switch = stamp, hz2, None   # ticket 5831: WRITER's argv 8
        self.follow_ms, self.switch_after = follow_ms, switch_after   # ticket 5896: WRITER's argv 8 too
        n = getattr(SteadyCameras, "_n", 0)
        SteadyCameras._n = n + 1
        self.ev_name = "Local\\VPRenderTestCams_%d_%s_%d" % (os.getpid(), rig.tag, n)
        self.ev = fx.Event(self.ev_name)
        self.switch = fx.Event(self.ev_name + "_hz2") if hz2 else None
        self.out = rig.tmp / ("cameras_%s_%d.json" % (rig.tag, n))
        self.rec = None

    def __enter__(self):
        paths = ";".join(str(Path(m.__file__).resolve().parent) for m in (fx, camblock))
        pans = [str(AWAY + (j if self.moving else 0)) for j in range(7)]
        self.p = subprocess.Popen([sys.executable, "-I", "-c", WRITER, paths, self.rig.section, str(self.rig.sec.seq),
                                   str(self.hz), "1" if self.moving else "0", self.ev_name, str(self.out),
                                   "%d,%s,%s,%s,%d" % (self.stamp, self.hz2 or "", self.ev_name + "_hz2" if self.hz2 else "",
                                                        self.follow_ms or "", self.switch_after)] + pans,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        line = self.p.stdout.readline()
        assert line.strip() == "ready", line + self.p.stdout.read()
        return self

    def __exit__(self, *a):
        self.ev.set()
        try:
            rest = self.p.communicate(timeout=10)[0]
        finally:
            if self.p.poll() is None:   # only this test's own writer, by its own handle
                self.p.kill()
                self.p.wait(5)
            self.ev.close()
            if self.switch:
                self.switch.close()
        assert self.p.returncode == 0, rest
        self.rec = json.loads(self.out.read_text(encoding="utf-8"))
        self.rig.sec.seq = self.rec["seq"]   # the rig's later cameras go on from the writer's seq

    def check(self, slack_ms):
        """The rig's clock held: no gap shorter than the period by slack_ms or more (a slip, a late camera re-anchored,
        only lengthens a gap). Returns a one-line summary."""
        r = self.rec
        late, gaps = sorted(r["late_ms"]), sorted(r["gaps_ms"])
        line = ("cameras: %d at %.0f Hz, lateness p50 %.3f max %.3f ms, gaps %.3f-%.3f ms, slips %d, priority %s"
                % (r["n"], self.hz, late[len(late) // 2], late[-1], gaps[0], gaps[-1], r["reanchors"], r["prio"]))
        assert gaps[0] > 1000.0 / self.hz - slack_ms, "the rig's camera clock gave a short gap (not the fit): " + line
        return line

    @property
    def gap_max_ms(self):
        """Ticket 5608: the longest time between two cameras (Cameras.gap_max_ms's meaning; a slip lengthens one gap)."""
        return max(self.rec["gaps_ms"] or [0.0])


def start(rig, **keys):
    rig.sec.write_camera(fx.synth_camera(frame=1, pan=AWAY))
    rig.tap(load_seq=1)
    # ticket 0749 (MC #18268): these cases measure the idle bake itself, so the window after a load (no idle bake while the
    # camera moves in the first 60 s) is off here; server/tests/render/bake_idle/ tests the window
    keys.setdefault("render_idle_bake_after_load_ms", 0)
    return rig.start_until(render_tiles="bake", render_baker="standin", render_test_bake_cpu_ms=BAKE_MS,
                           render_bake_budget_ms=BUDGET_MS, render_bake_rate=100000, **keys)


def run_to_ahead_done(rig, hz, moving, fit_line=True, steady=False, **keys):
    """A slow bake-ahead (36 tiles x BAKE_MS) while cameras arrive at hz; returns (the last residency line, the fit lines).
    fit_line: also wait for a 'residency fit 1s:' line (the fit writes its line a second after its first call with work,
    and the bake-ahead may end sooner). steady (ticket 5608): the cameras from SteadyCameras (a process of its own on an
    exact clock), its clock checked after the run (a short gap fails the run naming the rig), else Cameras' thread."""
    p = start(rig, **keys)
    with (SteadyCameras if steady else Cameras)(rig, hz, moving) as cams:
        rig.wait_residency(fx.ahead_done, p=p)
        if fit_line:
            rig.wait_log(r"residency fit 1s:", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    if steady:
        print(cams.check(CLOCK_SLACK_MS))
    lines = fx.residency_lines(rig.text())
    assert lines, rig.text()[-2000:]
    last = lines[-1]
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    last["camera_gap_max_ms"] = cams.gap_max_ms   # ticket 0839: the writer's longest gap, beside the residency's counters
    return last, fit_lines(rig.text())


def test_fit_cuts_the_slice_to_the_camera_gap(rig, fit_env):
    """Mode 1, a moving camera every 22.7 ms (FIT_HZ from SteadyCameras, ticket 5608), 8-ms bakes: the slices are
    admitted with their budget cut to the window before the next camera, so most end before a camera comes (few
    yields), and the bake-ahead completes."""
    fit_env("1")
    # ticket 5608: the cameras were Cameras' thread at 40 Hz (time.sleep: 25.4-27 ms solo, gaps of sd 10 ms and up to 60
    # ms under GIL holds in the pytest process, 5579), and 40 Hz is the fit's knife edge with 8-ms bakes (10.2): now an
    # exact clock in a process of its own, off the edge (two bakes a gap, a third would start past the window)
    period = 1000.0 / FIT_HZ
    last, fl = run_to_ahead_done(rig, hz=FIT_HZ, moving=True, steady=True)
    text = rig.text()
    assert "residency: idle bakes fitted between cameras: mode 1 (while the camera moves" in text, text[:3000]
    assert fl, text[-3000:]
    tot = fl[-1]
    assert tot["mode"] == 1, tot
    fitted = tot["tot_cut"] + tot["tot_admitted"]
    assert fitted >= 3 and tot["tot_fit_bakes"] >= 3, tot
    # the estimates: a bake of the stand-in takes BAKE_MS or a little more (ASan, load); the gap is under the period
    est = [d for d in fl if d["bake_ms"] > 0 and d["gap_ms"] >= 0]
    assert est, fl
    assert BAKE_MS * 0.9 <= est[-1]["bake_ms"] < BUDGET_MS / 2, est[-1]
    assert 0 <= est[-1]["gap_ms"] < period * 2, est[-1]
    # a slice that ends inside the budget before a camera comes is no yield: far fewer yields than slices
    print("fit:", tot, "residency:", {k: last.get(k) for k in ("idle_slices", "yields", "yield_wait_max_ms", "idle_slice_max_ms",
                                                               "camera_gap_max_ms")})
    assert last["idle_slices"] >= 4, last
    assert last["yields"] < 0.5 * last["idle_slices"], (last, tot)
    # ticket 0839, 0496's allowance of test_bake_yield.py: a slice ends at the first camera that waits, so when the load
    # starves the camera writer for longer than its period (61.5 ms against 50 beside 5-6 heavy jobs, 2026-11-27), a slice
    # may run that much longer, because no camera waited. The allowance is the writer's longest gap minus its period
    # (test_bake_yield.py's 1000 / 100 = 10 ms is its own rig's period, not a constant), so an unstarved writer adds
    # nothing and only the time a camera was late is allowed (MC #23179); with SteadyCameras only a slip (a camera the OS
    # held more than 2 ms, which re-anchors the writer's clock) lengthens a gap
    assert last["idle_slice_max_ms"] < BUDGET_MS / 2 + max(0.0, last["camera_gap_max_ms"] - period), last


def test_fit_off_keeps_the_slice_until_a_camera(rig, fit_env):
    """Negative and the default: without C5_RENDER_BAKE_FIT (mode 0) the slice before 0703, which runs until a camera
    waits (most slices end by a yield); no fit line is written."""
    fit_env(None)
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=True, fit_line=False)
    text = rig.text()
    assert "residency: idle bakes fitted between cameras: mode 0 (off: the slices before 0703" in text, text[:3000]
    assert fl == [], fl[:3]
    print("residency:", {k: last.get(k) for k in ("idle_slices", "yields", "yield_wait_max_ms", "idle_slice_max_ms")})
    assert last["idle_slices"] >= 4 and last["yields"] >= 0.5 * last["idle_slices"], last


def test_fit_needs_the_host_yield(rig, fit_env):
    """Negative: render_bake_yield=0: the fit is off whatever the switch says (the line names why), no fit line."""
    fit_env("2")
    p = start(rig, render_bake_yield=0)
    with Cameras(rig, 40.0, True):
        rig.wait_log(r"residency: idle bakes fitted between cameras: off \(render_bake_yield=0 or no host yield; mode 2 asked",
                     p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    assert fit_lines(rig.text()) == []


def test_fit_bad_switch_value_keeps_the_default(rig, fit_env):
    """Negative: C5_RENDER_BAKE_FIT=7 is named LOUD and the default (mode 0) is used."""
    fit_env("7")
    p = start(rig)
    with Cameras(rig, 40.0, True):
        rig.wait_log(r"LOUD: residency: C5_RENDER_BAKE_FIT is not 0, 1 or 2: the default \(0\) is used", p=p)
        rig.wait_log(r"residency: idle bakes fitted between cameras: mode 0 ", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]


def test_fit_at_rest_keeps_the_slice(rig, fit_env):
    """Mode 1 with a camera that does not move: every slice with a budget is the slice before 0703 (legacy), none is
    fitted, deferred or forced."""
    fit_env("1")
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=False)
    assert fl, rig.text()[-3000:]
    tot = fl[-1]
    assert tot["tot_legacy"] >= 1, tot
    assert tot["tot_admitted"] == 0 and tot["tot_cut"] == 0 and tot["tot_deferred"] == 0 and tot["tot_forced"] == 0, tot
    assert all(d["moving"] == 0 for d in fl), fl


def test_fit_bound_admits_one_bake_when_no_gap_fits(rig, fit_env):
    """Cameras faster than a bake (every ~2 ms against 8-ms bakes): no bake fits a gap, so the bakes wait (deferred) and
    the bound admits one bake at a time (forced), about four a second; the bake-ahead goes on."""
    fit_env("1")
    p = start(rig)
    with Cameras(rig, 500.0, True):
        rig.wait_log(r"residency fit 1s: .*\| tot .*forced=([4-9]|\d\d+) ", p=p, timeout=fx.WAIT_S)
        lines = fit_lines(rig.text())
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    tot = lines[-1]
    print("fit:", tot)
    assert tot["tot_deferred"] > tot["tot_forced"] >= 4, tot
    # a forced call makes one bake (its budget is spent after it); a fitted one may make more
    assert tot["tot_fit_bakes"] >= tot["tot_forced"], tot
    per_s = [d["forced"] for d in lines[1:]]   # the first line may cover less than a second
    assert per_s and max(per_s) <= 1000.0 / 250.0 + 1, lines


# ---- ticket 0882: the post-load bake-ahead inside the frame budget (research/05 terrain-bake-residency.md 10) ----------
END = (r"residency: post-load bake-ahead of load seq 1: ended \(([^)]*)\) (\d+) ms after the first drawn frame, the period "
       r"(\d+) ms: (\d+) bakes \((\d+) idle\); fit admitted (\d+) cut (\d+) deferred (\d+) forced (\d+) legacy (\d+); prep "
       r"worker (\d+) ms")


def test_post_load_fit_default_fits_the_bake_ahead_at_rest(rig, fit_env):
    """The default (mode 1; the stand-in has no pipeline, so the fit only) with 0703's fit off and a camera at rest every
    22.7 ms (FIT_HZ, off the fit's knife edge; ticket 5579): from the first drawn frame to the bake-ahead's end every slice is fitted (mode 2), so few slices end with a
    camera waiting; the period ends with the bake-ahead, its line names the counts, and the bake-ahead completes."""
    fit_env(None)
    p = start(rig)
    with SteadyCameras(rig, FIT_HZ, False) as cams:
        rig.wait_residency(fx.ahead_done, p=p)
        rig.wait_log(END, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    print(cams.check(CLOCK_SLACK_MS))
    text = rig.text()
    last = fx.residency_lines(text)[-1]
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    fl = fit_lines(text)
    assert "residency: post-load bake-ahead: mode 1 (ticket 0882, C5_RENDER_POST_LOAD_FIT)" in text, text[:4000]
    assert "no prep ahead (the stand-in baker has no pipeline): the fit only" in text, text[:4000]
    assert "residency: idle bakes fitted between cameras: mode 0 (off" in text, text[:4000]
    assert re.search(r"residency: post-load bake-ahead of load seq 1: fitted between cameras from \d+ ms after the first "
                     r"drawn frame \(mode 1, the fit only; ticket 0882\)", text), text[-4000:]
    m = re.search(END, text)
    assert m, text[-4000:]
    why, after, period, n, idle = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5))
    admitted, cut, deferred, forced = (int(m.group(i)) for i in (6, 7, 8, 9))
    print("end:", m.group(0), "residency:", {k: last.get(k) for k in ("idle_slices", "yields", "idle_slice_max_ms")})
    assert why == "the bake-ahead is complete" and 0 < period <= after, m.group(0)
    assert n >= 3 and admitted + cut >= 3 and admitted + cut + forced >= 1, m.group(0)
    assert int(m.group(11)) == 0, m.group(0)   # no worker without a pipeline
    # fitted slices mostly end before the next camera: fewer yields than the slices before 0882, which nearly all yield
    # (below). The period's estimates are medians (10.2), so under this rig's jittery Python cameras about half the
    # admitted bakes may still meet a camera (7 of 13 slices on the run_all of 2026-11-28 21:0x; 0703's p25 / p75 had
    # 2 of 17): the bound is three quarters. Ticket 5579: with SteadyCameras at FIT_HZ only the legacy slices (before four
    # bake samples) yield, 2 of 17-18
    assert last["idle_slices"] >= 4 and last["yields"] < 0.75 * last["idle_slices"], last
    # the fit's 1-s lines (a bake-ahead of about a second may end before the first): every one inside the period
    assert all(d["mode"] == 2 and d["plf"] == 1 for d in fl), fl
    assert not [ln for ln in text.splitlines() if "LOUD" in ln and "POST_LOAD" in ln], text[-2000:]


def test_post_load_fit_off_keeps_the_slices(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_POST_LOAD_FIT=0: the slices before 0882 (at rest most end with a camera waiting), no period
    line, no fit line."""
    fit_env(None)
    monkeypatch.setenv(PLF, "0")
    last, fl = run_to_ahead_done(rig, hz=40.0, moving=False, fit_line=False)
    text = rig.text()
    assert "residency: post-load bake-ahead: mode 0 (off: the slices before 0882" in text, text[:4000]
    assert "post-load bake-ahead of load" not in text and fl == [], text[-3000:]
    assert last["idle_slices"] >= 4 and last["yields"] >= 0.5 * last["idle_slices"], last


def test_post_load_fit_bad_value_keeps_the_default(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_POST_LOAD_FIT=7 is named LOUD and the default (mode 1) is used."""
    fit_env(None)
    monkeypatch.setenv(PLF, "7")
    p = start(rig)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"LOUD: residency: C5_RENDER_POST_LOAD_FIT is not 0, 1 or 2: the default \(1\) is used", p=p)
        rig.wait_log(r"residency: post-load bake-ahead: mode 1 \(ticket 0882", p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]


def test_post_load_fit_needs_the_host_yield(rig, fit_env):
    """Negative: render_bake_yield=0: the period is off (the line names why), no period or fit line."""
    fit_env(None)
    p = start(rig, render_bake_yield=0)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"residency: post-load bake-ahead: off \(render_bake_yield=0 or no host yield; mode 1 asked; ticket 0882\)",
                     p=p)
        rig.wait_residency(fx.ahead_done, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    assert "post-load bake-ahead of load" not in text and fit_lines(text) == [], text[-3000:]


def test_post_load_fit_bound_when_no_gap_fits(rig, fit_env):
    """Cameras at rest faster than a bake (every ~2 ms against 8-ms bakes): in the period no bake fits a gap, so the bakes
    wait and the bound admits one at a time (about four a second); the period stays open while the bake-ahead goes on."""
    fit_env(None)
    p = start(rig)
    with Cameras(rig, 500.0, False):
        rig.wait_log(r"residency fit 1s: mode=2 plf=1 .*\| tot .*forced=([4-9]|\d\d+) ", p=p, timeout=fx.WAIT_S)
        lines = fit_lines(rig.text())
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    tot = lines[-1]
    print("fit:", tot)
    assert tot["tot_deferred"] > tot["tot_forced"] >= 4, tot
    per_s = [d["forced"] for d in lines[1:]]
    assert per_s and max(per_s) <= 1000.0 / 250.0 + 1, lines
    assert "ended (the bake-ahead is complete)" not in rig.text(), rig.text()[-2000:]


LUA = "C5_RENDER_BAKE_LUA_YIELD"   # ticket 5604: how the post-load period gives way to Lua calls (0 or 1)
LUA_END = (r"residency: post-load bake-ahead of load seq 1: gave way to Lua calls: mode (\d), (\d+) calls served in the period, "
           r"(\d+) idle calls paused, (\d+) slices ended \(ticket 5604\)")


def lua_run(rig, monkeypatch, mode, per_ms, for_ms=5000):
    """A bake-ahead (36 tiles x BAKE_MS, a period of about half a second, opened about 2 s after the first drawn frame) while
    the host counts per_ms Lua calls a ms for its first for_ms; returns (END's match, LUA_END's numbers, the last residency line)."""
    if mode is None:
        monkeypatch.delenv(LUA, raising=False)
    else:
        monkeypatch.setenv(LUA, str(mode))
    p = start(rig, test_lua_calls_per_ms=per_ms, test_lua_for_ms=for_ms)
    with SteadyCameras(rig, FIT_HZ, False):
        rig.wait_residency(fx.ahead_done, p=p)
        rig.wait_log(LUA_END, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    m, n = re.search(END, text), re.search(LUA_END, text)
    assert m and n, text[-4000:]
    last = fx.residency_lines(text)[-1]
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    print(m.group(0), "|", n.group(0))
    return m, [int(x) for x in n.groups()], last


@pytest.mark.parametrize("mode", [None, 1], ids=["default", "1"])
def test_post_load_lua_pause_while_calls_are_dense(rig, fit_env, monkeypatch, mode):
    """300 Lua calls a ms for the host's first 5 s: in that time only the fit's bound admits a bake (one per 250 ms), so the
    period lasts past the loop's end; then the bake-ahead completes."""
    fit_env(None)
    m, (mode, calls, paused, ended), _ = lua_run(rig, monkeypatch, mode, 300)
    assert mode == 1 and calls > 1000 and paused >= 20, m.group(0)
    assert int(m.group(3)) > 1200, m.group(0)                     # the period: not complete inside the loop
    assert 4 <= int(m.group(9)) <= 20, m.group(0)                 # forced: the bound goes on


def test_post_load_lua_sparse_calls_do_not_pause(rig, fit_env, monkeypatch):
    """Negative: 2 calls a ms (an interface's ordinary frame, below kLuaDensePerMs): no pause."""
    fit_env(None)
    _, (mode, calls, paused, ended), _ = lua_run(rig, monkeypatch, 1, 2, for_ms=0)
    assert mode == 1 and calls > 0 and paused == 0 and ended == 0


def test_post_load_lua_no_pause_when_off(rig, fit_env, monkeypatch):
    """Negative: 0 never pauses, however dense the calls."""
    fit_env(None)
    m, (got, calls, paused, ended), _ = lua_run(rig, monkeypatch, 0, 300)
    assert got == 0 and paused == 0 and ended == 0
    assert int(m.group(3)) < 1200, m.group(0)


def test_post_load_lua_bad_value_keeps_the_default(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_BAKE_LUA_YIELD=9 is named LOUD and the default is used."""
    fit_env(None)
    monkeypatch.setenv(LUA, "9")
    p = start(rig)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"LOUD: residency: C5_RENDER_BAKE_LUA_YIELD is not 0 or 1: the default \(1\) is used", p=p)
        rig.wait_log(r"residency: post-load bake-ahead: gives way to Lua calls: mode \d", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    assert "gives way to Lua calls: mode 1, paused while calls are dense" in text, text[:4000]


GAP_EVERY = "C5_RENDER_FIT_GAP_EVERY"   # ticket 5831: the fit's gap sample in every gap (1) or only in one without a bake (0)
# ticket 5896: the case's cameras follow the host's publish by this much (inside the 14-ms bake that follows a publish), and
# the 90-Hz cameras begin this many published frames after the bake-ahead's period opened (was a wall-time sleep of 0.2 s)
FOLLOW_MS = 8.0
SWITCH_AFTER_FRAMES = 8


@pytest.mark.parametrize("every,stamp", [(None, True), ("1", True), ("0", True), ("1", False)],
                         ids=["default", "every", "clean_only", "no_readqpc"])
def test_post_load_gap_sample_follows_a_faster_camera(rig, fit_env, monkeypatch, every, stamp):
    """Ticket 5831: 14-ms bakes and a camera at rest every 27.8 ms (one bake fits a gap), then, once the fitted bakes run,
    every 11.1 ms (none fits). With a sample in every gap (the next camera's readQpc) the estimate follows within a few
    gaps and the bakes wait for the fit's bound. With samples only from gaps without a bake, as before 5831, or with
    cameras that carry no readQpc, no sample comes once every gap holds a bake: the old estimate stays and nearly every bake
    goes in, each ending after the next camera.

    Ticket 5896 (terrain-bake-residency.md 10.2): no camera is written while the host draws (FOLLOW_MS after its publish,
    and not sooner than the period), and the switch to 11.1 ms counts the host's frames, not wall time. Before, a camera
    that came during a draw made the host's next idle() call budget 0 (srv_render_host.cpp, cameraPending()): a gap without
    a bake, which the old rule samples at about 0 ms. Its estimate held only the four samples taken before the first fitted
    bake, so a few such gaps under load (2 to 5 in 5896's runs) turned its median below the bake and the old-rule cases
    failed (3 of 9 beside a 4-job build); that is the old rule's behaviour in a slow host, not the frozen estimate this case
    shows."""
    fit_env(None)
    monkeypatch.delenv(GAP_EVERY, raising=False)
    if every is not None:
        monkeypatch.setenv(GAP_EVERY, every)
    rig.sec.write_camera(fx.synth_camera(frame=1, pan=AWAY))
    rig.tap(load_seq=1)
    p = rig.start_until(render_tiles="bake", render_baker="standin", render_test_bake_cpu_ms=14.0, render_bake_budget_ms=BUDGET_MS,
                        render_bake_rate=100000, render_idle_bake_after_load_ms=0)
    with SteadyCameras(rig, 36.0, False, stamp=stamp, hz2=90.0, follow_ms=FOLLOW_MS, switch_after=SWITCH_AFTER_FRAMES) as cams:
        rig.wait_log(r"post-load bake-ahead of load seq 1: fitted between cameras from", p=p)
        cams.switch.set()   # four gaps for the first samples, then the first fitted bakes: SWITCH_AFTER_FRAMES frames
        rig.wait_residency(fx.ahead_done, p=p)
        rig.wait_log(END, p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
    text = rig.text()
    last = fx.residency_lines(text)[-1]
    m = re.search(END, text)
    print(m.group(0), "| residency:", {k: last.get(k) for k in ("idle_slices", "yields")}, "| cameras: switched at",
          cams.rec["switched_at"], "unfollowed", cams.rec["unfollowed"][-5:], "of", len(cams.rec["unfollowed"]))
    assert cams.rec["switched_at"] is not None, "the cameras never went to 90 Hz"
    assert last["land"] == 36 and last["ahead_done"] == 1 and last["failed"] == 0, last
    let_in, forced = int(m.group(6)) + int(m.group(7)), int(m.group(9))
    if every != "0" and stamp:
        assert let_in <= 22 and forced >= 6, m.group(0)
    else:
        assert let_in >= 25 and forced <= 5, m.group(0)
    assert "residency: the fit's gap sample: %s" % ("a gap without a bake" if every == "0" else "every gap") in text, text[:4000]


def test_post_load_gap_sample_bad_value_keeps_the_default(rig, fit_env, monkeypatch):
    """Negative: C5_RENDER_FIT_GAP_EVERY=2 is named LOUD and the default is used."""
    fit_env(None)
    monkeypatch.setenv(GAP_EVERY, "2")
    p = start(rig)
    with Cameras(rig, 40.0, False):
        rig.wait_log(r"LOUD: residency: C5_RENDER_FIT_GAP_EVERY is not 0 or 1: the default \(1\) is used", p=p)
        rig.wait_log(r"residency: the fit's gap sample: every gap", p=p)
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
