"""Issue 4105 (epic 0166): the decals in server.exe's bake. The scene's DecalTapReader (pid from the tap block), the
residency source's per-tile decals and re-bakes, the name resolution through farm_types.xml, render_decals, and the
failure route (decision 6, D118, D125): an install failure takes HostConfig::fatal once, an in-play fault never does.

The same rig as test_residency_source.py (render_host_test.exe = the render objects server.exe links, on a hidden
desktop; render_tiles=bake with the stand-in baker). This module is the fake decal tap: it creates the control block
`Local\\VPShellDecalTap.<this pid>` (the tap block of the rig names this process as the EXE) and one image section per
generation in the layout of shell/common/shell_decal_tap.h, as shell_composite.dll does. The pipeline baker with decals
(the pass itself, bit for bit without decals) is tested in render/tests/bake (c5r_bake_test) and render/tests/decal.

Every test sets C5_DOCUMENTS to a folder of its own, so the server's mod folders are the test's (never the user's).
Synthetic map: 6 x 6 plots = 384 x 384 height samples, all land; tile (x, y) = origin (64 x, 64 y).
"""
import ctypes
import os
import re
import struct
import time
from pathlib import Path

import pytest

import camblock
import renderfx as fx

MAGIC = 0x54443543           # 'C5DT'
READY, FAILED, OFF = 2, 3, 4
FAIL_PATTERN, FAIL_LAYOUT = 1, 3
OVERLAY_OFFSET = 3904       # VPSHELL_OVERLAYTAP_OFFSET (shell_shared.h): seq, state, failReason, exePid
WORLD = (0.0, 0.0, 384.0, 384.0)


def _align(n):
    return (n + 15) & ~15


def image(generation, decals, names, changed, load_seq=1, world=WORLD, uv=False):
    """A VPShellDecalImage: decals = [(rect, priority, pass, (t0, t1, t2), triangles)], vertices made per decal; uv:
    each vertex's texture coordinates equal its position (0642's frames), else 0."""
    hdr = 112
    nd, nn = len(decals), len(names)
    verts = b""
    recs = b""
    for i, (rect, prio, pas, tex, tris) in enumerate(decals):
        first = len(verts) // 8
        for k in range(3 * tris):
            px, py = 0x3C00 * (k & 1), 0x3C00 * ((k >> 1) & 1)
            verts += struct.pack("<HHHH", px, py, px if uv else 0, py if uv else 0)
        recs += struct.pack("<4ffI3IIII", *rect, prio, pas, *tex, first, tris, i)
    nvert = len(verts) // 8
    o_dec = _align(hdr)
    o_name = _align(o_dec + len(recs))
    namesb = b"".join(struct.pack("<II", 100 + i, 0) + n.encode("utf-8").ljust(192, b"\0") for i, n in enumerate(names))
    o_vert = _align(o_name + len(namesb))
    o_chg = _align(o_vert + len(verts))
    chg = b"".join(struct.pack("<4f", *r) for r in changed)
    total = _align(o_chg + len(chg))
    b = bytearray(total)
    struct.pack_into("<14I4fQII", b, 0, MAGIC, 1, hdr, 48, generation, load_seq, nd, nn, nvert, len(changed),
                     o_dec if nd else 0, o_name if nn else 0, o_vert if nvert else 0, o_chg if changed else 0, *world,
                     total, 0, 0)
    b[o_dec:o_dec + len(recs)] = recs
    b[o_name:o_name + len(namesb)] = namesb
    b[o_vert:o_vert + len(verts)] = verts
    b[o_chg:o_chg + len(chg)] = chg
    return bytes(b)


class FakeDecalTap:
    """The producer half of the decal tap (shell_composite.dll's side), for this process as the EXE."""

    def __init__(self):
        self.pid = os.getpid()
        self.ctl = fx.TapSection("Local\\VPShellDecalTap.%d" % self.pid, b"\0" * 4096, 4096)
        self.images = []
        self.seq = 0

    def block(self, state, generation=0, fail=0, img=None, fnv=None, load_seq=1):
        self.seq += 1
        ctypes.memmove(self.ctl.p, struct.pack("<I", self.seq | 1), 4)
        name = "Local\\VPShellDecal.%d.%d" % (self.pid, generation)
        nbytes = len(img) if img else 0
        ndec = struct.unpack_from("<I", img, 24)[0] if img else 0
        h = (fx.fnv1a64(img) if fnv is None else fnv) if img else 0
        body = struct.pack("<IIIIIIIQQqff", MAGIC, state, fail, self.pid, generation, load_seq, ndec, nbytes, h,
                           fx.qpc(), 1.0, 0.01)
        ctypes.memmove(self.ctl.p + 4, body, len(body))
        ctypes.memmove(self.ctl.p + 80, (name + "\0").encode("utf-16-le").ljust(128, b"\0"), 128)
        self.seq = (self.seq | 1) + 1
        ctypes.memmove(self.ctl.p, struct.pack("<I", self.seq), 4)

    def publish(self, generation, img, fnv=None, load_seq=1):
        sec = fx.TapSection("Local\\VPShellDecal.%d.%d" % (self.pid, generation), img, (len(img) + 0xFFFF) & ~0xFFFF)
        self.images.append(sec)
        self.block(READY, generation, img=img, fnv=fnv, load_seq=load_seq)
        return fx.qpc()

    def ack(self):
        g, r, pid = struct.unpack("<IiI", ctypes.string_at(self.ctl.p + 208, 12))
        return g, r, pid

    def wait_ack(self, generation, timeout=10.0):
        t = time.time() + timeout
        while time.time() < t:
            g, r, _ = self.ack()
            if g == generation:
                return r
            time.sleep(0.02)
        raise TimeoutError("no ack of generation %d (ack %r)" % (generation, self.ack()))

    def close(self):
        for s in self.images:
            s.close()
        self.ctl.close()


@pytest.fixture
def rig(tmp_path, hidden_desktop, built, exe, request, monkeypatch):
    docs = tmp_path / "docs"
    (docs / "My Games" / "Sid Meier's Civilization 5" / "MODS").mkdir(parents=True)
    monkeypatch.setenv("C5_DOCUMENTS", str(docs))
    # ticket 0958: the rig names this process as the EXE, and this process reads (the logs it waits on); its reads would hold
    # the install waits (srv_render_scene.h LoadWaitClock). 0 = no reads counted: the waits count the server's time, as the
    # cases below expect; test_install_wait_holds_while_the_load_progresses names its own progress source
    monkeypatch.setenv("C5_RENDER_LOAD_PROGRESS_PID", "0")
    r = fx.Rig(tmp_path, hidden_desktop, built, exe, request.node.name[:28].replace("[", "_").replace("]", ""))
    r.docs = docs
    yield r
    r.close()


@pytest.fixture
def tap():
    t = FakeDecalTap()
    yield t
    t.close()


class Cameras:
    """Camera blocks at 40 Hz from a thread (the bake-ahead and re-bakes run after each publish)."""

    def __init__(self, rig):
        import threading
        self.rig, self.stop, self.f = rig, False, 1
        self.t = threading.Thread(target=self.run, daemon=True)
        self.t.start()

    def run(self):
        while not self.stop:
            self.f += 1
            self.rig.sec.write_camera(fx.synth_camera(frame=self.f, pan=float(self.f % 7)))
            time.sleep(0.025)

    def close(self):
        self.stop = True
        self.t.join(2)


def start(rig, fatal=True, **keys):
    # render_fow=0, render_overlay=0: the fog and the overlay cannot install in this rig (no install, no overlay tap), and
    # with the fatal hook their routes would be taken too. Likewise render_ice=0 and render_shadow=0 (epic 0169, issue 4310):
    # the ice module cannot start without an install (an install failure, fatal), and the shadow tap's reader would be
    # Absent past its 20 s bound in this rig (no shadow section)
    cfg = dict(render_tiles="bake", render_baker="standin", render_decals=1, render_test_decal_trace=1000, render_fow=0,
               render_overlay=0, render_ice=0, render_shadow=0,
               # ticket 0749: these cases measure the bake-ahead and the re-bakes under moving cameras, so the window
               # after a load (no idle bake while the camera moves in the first 60 s) is off; bake_idle/ tests the window
               render_idle_bake_after_load_ms=0)
    cfg.update(keys)
    rig.sec.write_camera(fx.synth_camera(frame=1))
    rig.tap(load_seq=1)
    # ticket 0496: the run ends through --stop-event when the test has seen what it checks (rig.stop); it was a fixed
    # --seconds (4 to 13), which on a loaded machine or under ASan ended before 0365's 2 s decal hold and the bake-ahead
    return rig.start_until(extra=["--fatal-hook", "1"] if fatal else None, **cfg)


def fatal_or_set(rig, p, generation=1):
    """Ticket 0496: waits until the set of generation is either in use (render.log) or refused through the fatal hook
    (stdout), then for one more 'host 1s:' line (a second fatal call would be seen); was a fixed 1.5 s sleep."""
    rig._wait_text(lambda: rig.stdout() + rig.text(), "stdout or render.log",
                   r"result: fatal hook code|decals: set generation %d \(load 1\) in use" % generation, fx.WAIT_S, p)
    rig.wait_next_second(p)


def decal_totals(text):
    m = re.search(r"decal totals: (.*?)(;|$)", text, re.M)
    assert m, text[-2500:]
    return {k.strip(): int(v) for k, v in re.findall(r"([a-z -]+?) (-?\d+)", m.group(1))}


def res_totals(text):
    m = re.search(r"residency totals: (.*?)(;|$)", text, re.M)
    assert m, text[-2500:]
    return {k.strip(): int(v) for k, v in re.findall(r"([a-z ]+?) (-?\d+)", m.group(1))}


def decal_loud(text):
    """The LOUD lines of the decals (the rig's own, e.g. no install for the fog ramp, are not this module's)."""
    return [ln for ln in text.splitlines() if "LOUD: decal" in ln]


def traced_bakes(text):
    """(tile x, tile y, decals, set generation, qpc ms) of every traced bake with decals."""
    return [(int(a), int(b), int(n), int(g), float(q)) for a, b, n, g, q in
            re.findall(r"decals: bake \d+ tile \((\d+), (\d+)\) gen \d+ with (\d+) decals of set generation (\d+), areaChanged 1, "
                       r"t8 \d, at qpc ([\d.]+) ms", text)]


def fatal_calls(stdout):
    m = re.search(r"result: fatal hook calls (\d+)", stdout)
    assert m, stdout[-2000:]
    return int(m.group(1))


DEC_A = ((70.0, 70.0, 120.0, 110.0), 0.5, 0, (0, 1, 0xFFFFFFFF), 2)    # tile (1, 1) only (query square -2..66)
DEC_B = ((200.0, 200.0, 240.0, 240.0), 0.7, 0, (0, 1, 0xFFFFFFFF), 2)  # tile (3, 3) only
NAMES = ["RoadsandRails_new_D.dds", "RoadsandRails_new_H.dds"]


def test_decal_generations_rebake_exactly_their_tiles_after_the_set(rig, tap):
    """The field first, then generation 1 (decal A over tile (1, 1)) and generation 2 (decal B added over tile (3, 3),
    its rectangle in the changed block): each generation raises exactly the tiles of its rectangles, each re-bake carries
    that generation's set (never an older one after the raise: P13), every tile with decals is baked with areaChanged,
    and the residency re-bakes exactly 2 tiles. The stand-in ignores the decals; the trace shows what each bake carried."""
    p = start(rig)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete")
        q1 = tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
        assert tap.wait_ack(1) == 0
        rig.wait_log(r"decals: generation 1 \(after 0\): 1 changed rectangles raised 1 tiles")
        rig.wait_log(r"decals: bake \d+ tile \(1, 1\)")
        q2 = tap.publish(2, image(2, [DEC_A, DEC_B], NAMES, [DEC_B[0]]))
        assert tap.wait_ack(2) == 0
        rig.wait_log(r"decals: generation 2 \(after 1\): 1 changed rectangles raised 1 tiles")
        rig.wait_log(r"decals: bake \d+ tile \(3, 3\) gen \d+ with 1 decals of set generation 2")
        # one line per generation when its last raised land tile is re-baked (the D92 latency from the publication)
        m = rig.wait_log(r"decals: generation 2: its 1 land tiles re-baked, the last ([\d.]+) ms after the publication")
        assert 0 < float(m.group(1)) < 5000, m.group(0)
        rig.wait_log(r"decals: generation 1: its 1 land tiles re-baked")
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    bakes = traced_bakes(t)
    assert [(x, y, n, g) for x, y, n, g, _ in bakes] == [(1, 1, 1, 1), (3, 3, 1, 2)], bakes
    # each re-bake is later than the publication of its generation (QPC is machine-wide; the trace logs ms)
    ms = 1000.0 / fx.qpc_freq()
    assert bakes[0][4] > q1 * ms and bakes[1][4] > q2 * ms, (bakes, q1 * ms, q2 * ms)
    rt = res_totals(t)
    assert rt["bakes"] == 36 + rt["rebakes"] and rt["failed"] == 0, rt
    assert rt["rebakes"] == 2, rt   # exactly tile (1, 1) for generation 1 and tile (3, 3) for generation 2
    dt = decal_totals(t)
    assert dt["generation"] == 2 and dt["sets"] == 2 and dt["refused"] == 0 and dt["raises"] == 2 and dt["install failure"] == 0, dt
    assert decal_loud(t) == [], decal_loud(t)
    assert fatal_calls(rig.stdout()) == 0


def test_set_before_the_field_bakes_once_with_decals(rig, tap):
    """Generation 1 published before the field (the tap publishes during the load): the bake-ahead's first bake of
    tile (1, 1) already carries the decal and areaChanged; the change of generation 1 waits for the field and is then
    skipped (every bake of the new field drew it), so nothing is baked twice."""
    tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
    rig.sec.write_camera(fx.synth_camera(frame=1))
    # the overlay tap block names the EXE's pid before the field tap does (the composite writes it from its first Present)
    rig.sec.write(OVERLAY_OFFSET, struct.pack("<IIII", 2, 0, 0, os.getpid()))
    p = rig.start_until(extra=["--fatal-hook", "1"], render_tiles="bake", render_baker="standin", render_decals=1,
                        render_fow=0, render_overlay=0, render_ice=0, render_shadow=0,   # as start() (issue 4310)
                        render_test_decal_trace=1000)   # ticket 0496: was a fixed 5 s
    rig.wait_log(r"decals: set generation 1 \(load 1\) in use")   # applied; no field yet
    assert "terrain: field" not in rig.text()
    rig.tap(load_seq=1)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        time.sleep(1.0)
        rig.wait_next_residency(p)
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    assert [(x, y, g) for x, y, n, g, _ in traced_bakes(t)] == [(1, 1, 1)], traced_bakes(t)
    rt = res_totals(t)
    assert rt["bakes"] == 36 and rt["rebakes"] == 0, rt
    assert re.search(r"decal_changes_skipped=1", t), t[-2000:]
    assert "bake-ahead of load 1 waits" not in t, t[-2000:]   # 0365: a set of the load is in force: no wait
    assert fatal_calls(rig.stdout()) == 0


def _start_without_set(rig, camera=True):
    """The rig of test_set_before_the_field_bakes_once_with_decals without the set: the overlay tap block names this
    process as the EXE (the reader is made), one camera block (camera=False: none, so nothing is drawn and no visible tile
    is baked until the test writes one), no field yet."""
    if camera:
        rig.sec.write_camera(fx.synth_camera(frame=1))
    rig.sec.write(OVERLAY_OFFSET, struct.pack("<IIII", 2, 0, 0, os.getpid()))
    return rig.start_until(extra=["--fatal-hook", "1"], render_tiles="bake", render_baker="standin", render_decals=1,
                           render_fow=0, render_overlay=0, render_ice=0, render_shadow=0,
                           render_test_decal_trace=1000)   # ticket 0496: was a fixed 8 s


def test_set_after_the_field_within_the_wait_bakes_once(rig, tap):
    """0365 (terrain-decals.md 19.3): the field first, no set yet: the bake-ahead waits for the load's first set; generation
    1, published 0.3 s after the field, ends the wait, and every tile is baked once, tile (1, 1) with the decal: its change
    is skipped (nothing was resident when it arrived), nothing is baked twice. No camera before the set: the visible tiles
    (which the wait does not hold, so a player never sees a gray frame for it) would be baked at once and, if the set
    names them, again."""
    p = _start_without_set(rig, camera=False)
    rig.wait_log(r"decals: control section .* opened")
    rig.tap(load_seq=1)
    rig.wait_log(r"residency: bake-ahead of load 1 waits up to 2000 ms for the load's first decal set \(no set yet\)")
    time.sleep(0.3)
    tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
    assert tap.wait_ack(1) == 0
    m = rig.wait_log(r"residency: bake-ahead of load 1 resumed after ([\d.]+) ms: decal set generation 1 \(load 1\) arrived")
    assert 200 < float(m.group(1)) < 2000, m.group(0)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        time.sleep(1.0)
        rig.wait_next_residency(p)
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    assert [(x, y, g) for x, y, n, g, _ in traced_bakes(t)] == [(1, 1, 1)], traced_bakes(t)
    rt = res_totals(t)
    assert rt["bakes"] == 36 and rt["rebakes"] == 0, rt
    assert re.search(r"decal_changes_skipped=1", t), t[-2000:]
    assert fatal_calls(rig.stdout()) == 0


def test_set_after_the_wait_bound_rebakes_its_tiles(rig, tap):
    """0365, the negative of the wait: no set within its 2,000 ms: the bake-ahead goes on at the bound (a set later than
    the bound costs what it cost before 0365); generation 1 published after the bake-ahead raises tile (1, 1), which had
    a bake, and re-bakes it once with the decal; the re-bake line names that one tile."""
    p = _start_without_set(rig)
    rig.wait_log(r"decals: control section .* opened")
    rig.tap(load_seq=1)
    m = rig.wait_log(r"residency: bake-ahead of load 1 resumed after ([\d.]+) ms: the bound passed without a set")
    assert 1990 < float(m.group(1)) < 4000, m.group(0)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete")
        tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
        assert tap.wait_ack(1) == 0
        rig.wait_log(r"decals: generation 1: its 1 re-baked land tiles \(a bake before the raise\) done, the last [\d.]+ ms after")
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    assert [(x, y, g) for x, y, n, g, _ in traced_bakes(t)] == [(1, 1, 1)], traced_bakes(t)
    rt = res_totals(t)
    assert rt["bakes"] == 37 and rt["rebakes"] == 1, rt
    assert fatal_calls(rig.stdout()) == 0


def test_refused_image_keeps_the_last_good_set_and_counts(rig, tap):
    """In play: generation 2 with a wrong hash, then generation 3 with a record past its vertices: each refused (acked
    with its code), LOUD, counted; the set of generation 1 stays in force and nothing is re-baked for them; generation 4
    (good) is applied. Never the fatal route."""
    p = start(rig)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete")
        tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
        assert tap.wait_ack(1) == 0
        rig.wait_log(r"decals: bake \d+ tile \(1, 1\)")
        tap.publish(2, image(2, [DEC_A, DEC_B], NAMES, [DEC_B[0]]), fnv=12345)
        assert tap.wait_ack(2) == -1                                    # hash
        bad = image(3, [DEC_A, (DEC_B[0], 0.7, 0, (0, 1, 0xFFFFFFFF), 2)], NAMES, [DEC_B[0]])
        bad = bytearray(bad)
        struct.pack_into("<I", bad, 112 + 48 + 36, 999)                  # decal 1's firstVertex past the block
        tap.publish(3, bytes(bad))
        assert tap.wait_ack(3) == 5                                      # BadLayout
        rig.wait_log(r"LOUD: decals: in play: an image was refused .* \(2 refused so far\)")
        tap.publish(4, image(4, [DEC_A, DEC_B], NAMES, [DEC_B[0]]))
        assert tap.wait_ack(4) == 0
        rig.wait_log(r"decals: bake \d+ tile \(3, 3\) gen \d+ with 1 decals of set generation 4")
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    dt = decal_totals(t)
    assert dt["refused"] == 2 and dt["in-play faults"] == 2 and dt["generation"] == 4 and dt["install failure"] == 0, dt
    # between generation 1 and 4 no bake carried another set
    assert all(g in (1, 4) for _, _, _, g, _ in traced_bakes(t)), traced_bakes(t)
    assert fatal_calls(rig.stdout()) == 0
    s, line = fx.summary(rig.stdout())
    assert s["state"] == "STOPPED", line


def test_tap_failed_layout_in_play_is_loud_not_fatal(rig, tap):
    """In play: the tap goes FAILED LAYOUT after generation 1 (it retries): LOUD once, counted, the set stays."""
    p = start(rig)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete")
        tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
        assert tap.wait_ack(1) == 0
        tap.block(FAILED, 1, fail=FAIL_LAYOUT)
        rig.wait_log(r"LOUD: decals: in play: the tap says FAILED LAYOUT")
    finally:
        cams.close()
    assert rig.stop(p) == 0
    dt = decal_totals(rig.text())
    assert dt["in-play faults"] == 1 and dt["generation"] == 1 and dt["install failure"] == 0, dt
    assert fatal_calls(rig.stdout()) == 0


def test_option_off_reads_nothing(rig, tap):
    """render_decals=0: no reader, no decal pass, no decal totals, nothing acked, no fatal route even without decals."""
    tap.publish(1, image(1, [DEC_A], NAMES, [DEC_A[0]]))
    p = start(rig, render_decals=0, render_test_decal_wait_ms=500)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        time.sleep(1.5)
        rig.wait_next_residency(p)
    finally:
        cams.close()
    assert rig.stop(p) == 0
    t = rig.text()
    assert "residency: render_decals=0: no decals" in t, t[:3000]
    assert "decals: reader" not in t and "decal totals" not in t and "decals: bake" not in t, t[-2000:]
    assert tap.ack()[0] == 0
    assert res_totals(t)["rebakes"] == 0
    assert fatal_calls(rig.stdout()) == 0


def test_option_refused(rig):
    """Negative: render_decals other than 0 / 1, a wait outside 100..600000: the config is refused (exit 2)."""
    for k, v in (("render_decals", "2"), ("render_test_decal_wait_ms", "50"), ("render_test_decal_trace", "-1")):
        p = start(rig, **{k: v})
        assert rig.finish(p) == 2, rig.stdout()
        assert "config refused" in rig.stdout() and k in rig.stdout(), rig.stdout()


@pytest.mark.parametrize("case", ["no_tap", "pattern", "seh"])
def test_install_failure_is_fatal_once(rig, tap, case):
    """Install: no decal set within the bound after the field and a valid camera grid (no control block at all: a
    composite without the tap), or the control block FAILED PATTERN / SEH: LOUD once, the fatal hook exactly once with
    the reason, the process goes on (the test hook returns)."""
    if case == "no_tap":
        tap.close()
        tap.ctl = fx.TapSection("Local\\VPRenderTestNoDecal_%d" % os.getpid(), b"\0" * 64, 64)
        tap.images = []
    elif case == "pattern":
        tap.block(FAILED, 0, fail=FAIL_PATTERN)
    else:
        tap.block(FAILED, 0, fail=2)
    p = start(rig, render_test_decal_wait_ms=1500)
    cams = Cameras(rig)
    try:
        rig.wait_stdout(r"result: fatal hook code", p=p)   # ticket 0496: was a 3.5 s sleep in a fixed 4 s run
        rig.wait_next_second(p)
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    out = rig.stdout()
    assert fatal_calls(out) == 1, out[-3000:]
    m = re.search(r"result: fatal hook code (\d+): (.*)", out)
    assert m and int(m.group(1)) == 5, out[-2000:]
    want = {"no_tap": "no decal set within 1500 ms after the load", "pattern": "FAILED PATTERN", "seh": "FAILED SEH"}[case]
    assert want in m.group(2) and "D125" not in m.group(2), m.group(2)   # ticket 0859: no internal ids in the fatal reason
    t = rig.text()
    assert len(re.findall(r"LOUD: decals cannot install", t)) == 1, t[-3000:]
    assert decal_totals(t)["install failure"] == 1


def test_install_wait_counts_from_the_exes_first_map_scene(rig, tap):
    """Ticket 0491 (fog-of-war.md 7.6): with an overlay source (render_overlay=1) the decal wait counts from the EXE's first
    map scene of the load (the overlay tap's first copy after the field), since on a huge late load the EXE is still
    loading for 12-14 s after the field and its decal tap publishes the first set 22.7 s after it (9074's T1100, run d2).
    Here the tap block stays NONE (the EXE draws no map scene): past the 1,500-ms wait there is one note and no failure;
    the slow-load bound (6 x the wait, 9,000 ms from the field) ends it, fatal once, the text naming the missing scene."""
    tap.close()
    tap.ctl = fx.TapSection("Local\\VPRenderTestNoDecal_%d" % os.getpid(), b"\0" * 64, 64)
    tap.images = []
    rig.sec.write(OVERLAY_OFFSET, struct.pack("<IIII", 2, 0, 0, os.getpid()))   # the overlay tap block: NONE, no pair
    t0 = time.monotonic()
    p = start(rig, render_test_decal_wait_ms=1500, render_overlay=1)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"decals: no decal set \d+ ms after the field, and the EXE has drawn no map scene of the load yet \(its "
                     r"load goes on\): the 1500 ms count from that scene, at most 9000 ms from the field \(decalWaitMs x 6; "
                     r"ticket 0491\)")
        assert "decals cannot install" not in rig.text(), rig.text()[-2000:]
        m = rig.wait_log(r"LOUD: decals cannot install: no decal set within 1500 ms after the load .*?; (\d+) ms after the "
                         r"field, the EXE drew no map scene of the load; the slow-load bound 9000 ms, ticket 0491; \d+ ms of it "
                         r"without load progress")
        assert 9000 <= int(m.group(1)) < 11000, m.group(0)
        assert time.monotonic() - t0 >= 9.0
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    out = rig.stdout()
    assert fatal_calls(out) == 1, out[-3000:]
    t = rig.text()
    assert len(re.findall(r"LOUD: decals cannot install", t)) == 1, t[-3000:]
    assert len(re.findall(r"the EXE has drawn no map scene of the load yet", t)) == 1, t[-3000:]


# ticket 0958: a stand-in for a loading EXE: once the file argv[3] exists, reads the file argv[1] in 64 KiB chunks
# (unbuffered: each one a ReadFile) for argv[2] seconds, about 2-3 MB/s, then idles until it is ended (its pid stays valid)
READER = ("import os, sys, time\n"
          "while not os.path.exists(sys.argv[3]):\n"
          "    time.sleep(0.01)\n"
          "f = open(sys.argv[1], 'rb', buffering=0)\n"
          "t = time.monotonic() + float(sys.argv[2])\n"
          "while time.monotonic() < t:\n"
          "    f.seek(0)\n"
          "    f.read(65536)\n"
          "    time.sleep(0.02)\n"
          "time.sleep(600)\n")


@pytest.mark.parametrize("source", ["reads", "tap"])
def test_install_wait_holds_while_the_load_progresses(rig, tap, monkeypatch, tmp_path, source):
    """Ticket 0958 (terrain-bake-slow-first-use.md 7.6): the decal wait counts only time without load progress. reads: no
    control block (a composite without the tap) and an 'EXE' (C5_RENDER_LOAD_PROGRESS_PID, a helper process) that reads for
    5 s; tap: the control block NONE, republished every 300 ms for 5 s (the tap's own progress). Either holds the 1,500-ms
    wait (one note that the wait goes on, no failure); once the progress stops the wait ends one hold (1 s) plus the bound
    later, fatal once, the text naming the time without progress and the time held."""
    import subprocess
    import sys
    hold_s = 5.0
    helper = None
    go = tmp_path / "go"
    if source == "reads":
        tap.close()
        tap.ctl = fx.TapSection("Local\\VPRenderTestNoDecal_%d" % os.getpid(), b"\0" * 64, 64)
        tap.images = []
        data = tmp_path / "load.bin"
        data.write_bytes(b"x" * (1 << 20))
        helper = subprocess.Popen([sys.executable, "-I", "-c", READER, str(data), str(hold_s), str(go)], creationflags=0x08000000)
        monkeypatch.setenv("C5_RENDER_LOAD_PROGRESS_PID", str(helper.pid))
    else:
        tap.block(0, 0)   # NONE: the tap is there, no set yet
    try:
        p = start(rig, render_test_decal_wait_ms=1500)
        cams = Cameras(rig)
        try:
            rig.wait_log(r"terrain: tap load seq 1 read")   # the field: the wait begins with the next camera
            go.write_bytes(b"")
            t0 = time.monotonic()
            if source == "tap":
                while time.monotonic() - t0 < hold_s:
                    tap.block(0, 0)
                    time.sleep(0.3)
            else:
                time.sleep(hold_s)
            assert "decals cannot install" not in rig.text(), rig.text()[-2000:]
            rig.wait_log(r"decals: no decal set \d+ ms after the field \(counted from the field\), the wait goes on: \d+ ms of it "
                         r"without load progress")
            m = rig.wait_log(r"LOUD: decals cannot install: no decal set within 1500 ms after the load .*?; (\d+) ms after the "
                             r"field, counted from the field \(no overlay source\); the slow-load bound 9000 ms, ticket 0491; (\d+) ms "
                             r"of it without load progress, (\d+) ms held by progress")
            waited, counted, held = (int(x) for x in m.groups())
            assert waited >= hold_s * 1000 and counted >= 1500 and held >= 2000, m.group(0)
        finally:
            cams.close()
        assert rig.stop(p) == 0, rig.stdout()[-2000:]
        out = rig.stdout()
        assert fatal_calls(out) == 1, out[-3000:]
        t = rig.text()
        assert len(re.findall(r"LOUD: decals cannot install", t)) == 1, t[-3000:]
        if source == "reads":
            assert re.search(r"scene: install waits: the reads of pid %d are the load's progress" % helper.pid, t), t[-3000:]
    finally:
        if helper:
            helper.kill()
            helper.wait(10)


def test_tap_off_is_loud_once_and_not_fatal(rig, tap):
    """The composite's decal_tap=0 (state OFF, a test switch): LOUD once, no decals, the bound does not apply."""
    tap.block(OFF, 0)
    p = start(rig, render_test_decal_wait_ms=1000)
    cams = Cameras(rig)
    try:
        # ticket 0496: was a 3 s sleep in a fixed 4 s run
        rig.wait_log(r"LOUD: decals: the tap is OFF", p=p)
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        time.sleep(1.5)
        rig.wait_next_second(p)
    finally:
        cams.close()
    assert rig.stop(p) == 0
    t = rig.text()
    assert len(re.findall(r"LOUD: decals: the tap is OFF", t)) == 1, t[-2000:]
    assert fatal_calls(rig.stdout()) == 0


def _install(tmp, files):
    inst = tmp / "install"
    (inst / "Resource").mkdir(parents=True, exist_ok=True)
    (inst / "Assets").mkdir(parents=True, exist_ok=True)
    for rel, data in files.items():
        f = inst / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(data)
    return inst


FARM_XML = b"""<?xml version="1.0" encoding="utf-8"?>
<!-- a comment -->
<FarmTypes>
  <Crops_Half_Built>
    <Crop_01 albedo="assets/Decals/Crops/Crops_Half_Built_01_D.dds" heightmap="assets/Decals/Crops/Crops_Generic_01_H.dds" priority="0.5"/>
  </Crops_Half_Built>
  <Crops_Africa>
    <Crop_01 albedo="assets/Decals/Crops/Crops_Africa_01_D.dds" priority="0.5"/>
    <Crop_02 albedo="crops_maize_d.dds" heightmap='assets/Decals/Crops/Crops_Generic_02_H.dds' priority="0.5"></Crop_02>
  </Crops_Africa>
</FarmTypes>
"""


def test_farm_references_resolve_through_the_mods_farm_types(rig, tap):
    """Names: '@farm_types.xml/Crops_Africa/1/albedo' resolves through the farm_types.xml of the mods' folder (above
    the install's own, which names another file) to crops_maize_d.dds, found in the mod folder; a plain name is found in
    the install's Assets. The set is accepted, the tile baked with it, no fatal."""
    inst = _install(rig.tmp, {"Assets/Decals/RoadsandRails_new_D.dds": b"x", "Assets/Decals/RoadsandRails_new_H.dds": b"x",
                              "Assets/Gameplay/farm_types.xml": FARM_XML.replace(b"crops_maize_d.dds", b"stock_only.dds")})
    mod = rig.docs / "My Games" / "Sid Meier's Civilization 5" / "MODS" / "(2) Test Mod"
    (mod / "Core").mkdir(parents=True)
    (mod / "Core" / "farm_types.xml").write_bytes(FARM_XML)
    (mod / "Art").mkdir()
    (mod / "Art" / "crops_maize_d.dds").write_bytes(b"x")
    (mod / "Art" / "Crops_Generic_02_H.dds").write_bytes(b"x")
    names = ["RoadsandRails_new_D.dds", "@farm_types.xml/Crops_Africa/1/albedo", "@farm_types.xml/crops_africa/1/HEIGHTMAP"]
    dec = (DEC_A[0], 0.5, 0, (1, 2, 0xFFFFFFFF), 2)
    p = start(rig, render_bake_install=str(inst))
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete")
        tap.publish(1, image(1, [dec], names, [dec[0]]))
        assert tap.wait_ack(1) == 0
        rig.wait_log(r"decals: set generation 1 \(load 1\) in use: 1 decals, 3 names \(2 farm references resolved\)")
        rig.wait_log(r"decals: bake \d+ tile \(1, 1\)")
    finally:
        cams.close()
    assert rig.stop(p) == 0
    t = rig.text()
    assert re.search(r"decals: farm_types.xml from .*\(2\) Test Mod.*: \d+ attributes", t), t[-3000:]
    assert fatal_calls(rig.stdout()) == 0 and decal_loud(t) == [], decal_loud(t)


def left_out(text):
    """Ticket 5858: the LOUD lines of names whose decals were left out."""
    return [ln for ln in decal_loud(text) if "are left out (nothing is drawn there)" in ln]


@pytest.mark.parametrize("case", ["missing_file", "no_attribute", "empty_attribute"])
def test_one_unknown_name_leaves_out_its_decal(rig, tap, case):
    """Ticket 5858: one wrong entry of a mod among good ones. A texture the install and the mods' folders lack, a reference to
    an attribute farm_types.xml does not have, and one whose value is empty: the decals that use it are left out, the set is
    used with the others, the game goes on; one LOUD line for the name, naming it and where it was looked for, though two more
    generations carry it (a live change that adds a good decal, then one that takes the bad one away)."""
    bad, say = {"missing_file": ("not_there_d.dds", "texture 'not_there_d.dds' is not in the install or the mods' folders"),
                "no_attribute": ("@farm_types.xml/Crops_Africa/0/heightmap", "names no attribute of the farm_types.xml"),
                "empty_attribute": ("@farm_types.xml/Crops_Wheat/0/albedo", "is an empty attribute in farm_types.xml")}[case]
    xml = FARM_XML.replace(b"</FarmTypes>", b'<Crops_Wheat><Crop_01 albedo=""/></Crops_Wheat></FarmTypes>')
    inst = _install(rig.tmp, {"Assets/Decals/RoadsandRails_new_D.dds": b"x", "Assets/Decals/RoadsandRails_new_H.dds": b"x",
                              "Assets/Gameplay/farm_types.xml": xml})
    (rig.docs / "My Games" / "Sid Meier's Civilization 5" / "MODS" / "(3) Wrong Entry").mkdir()
    names = [bad] + NAMES                                                  # the bad name first: a hole would move the others
    wrong = (DEC_A[0], 0.5, 0, (1, 2, 0), 2)                               # tile (1, 1): its spec is the bad name
    good = (DEC_B[0], 0.7, 0, (1, 2, 0xFFFFFFFF), 2)                       # tile (3, 3)
    good2 = ((330.0, 70.0, 370.0, 110.0), 0.5, 0, (1, 2, 0xFFFFFFFF), 2)   # tile (5, 1)
    p = start(rig, render_bake_install=str(inst))
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        tap.publish(1, image(1, [wrong, good], names, [wrong[0], good[0]]))
        assert tap.wait_ack(1) == 0
        fatal_or_set(rig, p)
        assert "result: fatal hook code" not in rig.stdout(), rig.stdout()[-2000:]   # the fault: one name ended the game
        rig.wait_log(r"decals: bake \d+ tile \(3, 3\) gen \d+ with 1 decals of set generation 1", p=p)
        tap.publish(2, image(2, [wrong, good, good2], names, [good2[0]]))
        assert tap.wait_ack(2) == 0
        rig.wait_log(r"decals: bake \d+ tile \(5, 1\) gen \d+ with 1 decals of set generation 2", p=p)
        tap.publish(3, image(3, [good, good2], names, [wrong[0]]))
        assert tap.wait_ack(3) == 0
        rig.wait_log(r"decals: generation 3: its 1 land tiles re-baked", p=p)
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    t = rig.text()
    assert fatal_calls(rig.stdout()) == 0
    lines = left_out(t)
    assert len(lines) == 1 and decal_loud(t) == lines, decal_loud(t)
    for s in (bad, say, "looked for in '%s'" % inst, "(3) Wrong Entry", "the 1 decals of set generation 1"):
        assert s in lines[0], (s, lines[0])
    use = [re.search(r"set generation %d \(load 1\) in use: (\d+) decals, 3 names.* ms(.*)" % g, t) for g in (1, 2, 3)]
    assert [m and m.groups() for m in use] == [("2", ", 1 decals left out (ticket 5858)"),
                                               ("3", ", 1 decals left out (ticket 5858)"), ("2", "")], use
    dt = decal_totals(t)
    assert dt["sets"] == 3 and dt["sets refused by names"] == 0 and dt["install failure"] == 0, dt


@pytest.mark.parametrize("lost, names, ends", [(7, 7, False), (8, 16, False), (9, 17, True), (8, 8, True)])
def test_a_set_without_most_of_its_names_is_an_install_failure(rig, tap, lost, names, ends):
    """Ticket 5858's bound (DecalNamesBroken): at least 8 distinct names and more than half of the set's cannot be had: the
    install is broken, not an entry: the set is refused, LOUD once, fatal once, as before 5858. Below it the game goes on with
    one LOUD line per name. One decal uses every lost name in turn, as a broken install's would."""
    have = ["there_%02d.dds" % i for i in range(names - lost)]
    gone = ["gone_%02d.dds" % i for i in range(lost)]
    inst = _install(rig.tmp, dict({"Assets/Decals/" + n: b"x" for n in have}, **{"Assets/Decals/other.dds": b"x"}))
    table = gone + have
    decs = [((70.0 + i, 70.0, 80.0 + i, 80.0), 0.5, 0, (i, 0xFFFFFFFF, 0xFFFFFFFF), 2) for i in range(len(table))]
    p = start(rig, render_bake_install=str(inst))
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        tap.publish(1, image(1, decs, table, [(70.0, 70.0, 100.0, 80.0)]))
        assert tap.wait_ack(1) == 0
        fatal_or_set(rig, p)
    finally:
        cams.close()
    assert rig.stop(p) == 0, rig.stdout()[-2000:]
    out, t = rig.stdout(), rig.text()
    assert fatal_calls(out) == int(ends), out[-2000:]
    assert decal_totals(t)["sets refused by names"] == int(ends)
    if ends:
        why = re.search(r"result: fatal hook code 5: (.*)", out).group(1)
        assert "texture 'gone_00.dds' is not in the install or the mods' folders; %d of the set's %d names cannot be had" % (
            lost, names) in why, why
        assert left_out(t) == [] and traced_bakes(t) == [], left_out(t)
    else:
        assert sorted(re.search(r"texture '([^']*)'", ln).group(1) for ln in left_out(t)) == gone, left_out(t)
        assert ", %d decals left out (ticket 5858)" % lost in t, t[-2000:]


def test_no_farm_types_is_an_install_failure(rig, tap):
    """A reference and no farm_types.xml at all: not an entry but the file every farm field is named in. The set is refused by
    the residency (the previous one stays), LOUD once, fatal once (ticket 5858 changed the other cases of this test)."""
    inst = _install(rig.tmp, {"Assets/Decals/RoadsandRails_new_D.dds": b"x"})
    names = ["RoadsandRails_new_D.dds", "@farm_types.xml/Crops_Africa/0/albedo"]
    p = start(rig, render_bake_install=str(inst))
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        dec = (DEC_A[0], 0.5, 0, (0, 1, 0xFFFFFFFF), 2)
        tap.publish(1, image(1, [dec], names, [dec[0]]))
        assert tap.wait_ack(1) == 0                     # the reader accepts the image; the names fail in the residency
        fatal_or_set(rig, p)                            # ticket 0496: was a 1.5 s sleep in a fixed 4 s run
    finally:
        cams.close()
    assert rig.stop(p) == 0
    out, t = rig.stdout(), rig.text()
    assert fatal_calls(out) == 1, out[-2000:]
    why = re.search(r"result: fatal hook code 5: (.*)", out).group(1)
    assert "farm_types.xml cannot be read" in why, why
    assert traced_bakes(t) == [], traced_bakes(t)        # no bake ever carried the refused set
    assert decal_totals(t)["sets refused by names"] == 1


# ---- ticket 5732: ServerFarmFields changed at a load, and the load's decal set (live-options.md 6.5) ----
FARM_CATS = ["Crops_Half_Built", "Crops_Africa", "Crops_America", "Crops_Asia", "Crops_Europe", "Crops_Wheat", "Crops_Wheat_HB",
             "Crops_Damage"]
FARM_ALL_XML = ("<FarmTypes>%s</FarmTypes>" % "".join(
    "<%s>%s</%s>" % (c, "".join('<Crop_%02d albedo="crop_d.dds" heightmap="crop_h.dds" priority="0.5"/>' % k for k in (1, 2)), c)
    for c in FARM_CATS)).encode()
FARM_NAMES = NAMES + ["@farm_types.xml/Crops_Africa/0/albedo", "@farm_types.xml/Crops_Africa/0/heightmap", "blank_texture.dds"]
GAME_FARM = ((205.0, 205.0, 235.0, 235.0), 0.5, 0, (2, 3, 4), 2)   # a field as the game lays it out: tile (3, 3) only
ACTS = r"ServerFarmFields = %d acts from this load on"
REJOIN = r"farmfields: the producer went with load (\d+): decal set generation (\d+) joined again"


class FarmLoads:
    """render_host_test with 12 farms in the feed and the fake decal tap. One load after another of the same field, so every
    tile whose heights are the same keeps its bake. An option change is announced by the host's test_live_set."""

    def __init__(self, rig, tap, start, sets):
        self.rig, self.tap, self.seq, self.frame, self.n = rig, tap, 1, 1, 0
        opt = rig.tmp / "VP64Options.ini"
        opt.write_text("[Renderer]\nServerFarmFields = %d\n" % start, encoding="utf-8")
        inst = _install(rig.tmp, {"Assets/Gameplay/farm_types.xml": FARM_ALL_XML, **{"Assets/Decals/" + n: b"x" for n in
                                  NAMES + ["crop_d.dds", "crop_h.dds", "blank_texture.dds"]}})
        rig.sec.write_camera(fx.synth_camera(frame=1))
        rig.sec.write(OVERLAY_OFFSET, struct.pack("<IIII", 2, 0, 0, os.getpid()))
        keys = {"render_farmfields": "1"} if start else {}
        self.p = rig.start_until(extra=["--feed-farm", "7", "--feed-art", "3", "--feed-table", "6x2", "--feed-rounds", "0"], feed_plots=12,
                                 options_file=opt, render_tiles="bake", render_baker="standin", render_decals=1, render_fow=0,
                                 render_overlay=0, render_ice=0, render_shadow=0, render_test_decal_trace=4000,
                                 render_idle_bake_after_load_ms=0, render_bake_install=str(inst), test_live_at_ms="6000",
                                 test_live_every_ms="6000", test_live_set=sets, **keys)

    def until(self, pattern, read=None, after=0, seconds=60):   # cameras of the load on the screen until the pattern is there
        read = read or self.rig.text
        t_end = time.time() + seconds
        while True:
            m = re.compile(pattern).search(read(), after)
            if m:
                return m
            assert time.time() < t_end and self.p.alive(), (pattern, read()[-3000:], self.rig.stdout()[-800:])
            self.frame += 1
            self.rig.sec.write_camera(fx.synth_camera(frame=self.frame, pan=float(self.frame % 7), grid_seq=self.seq))
            time.sleep(0.03)

    def announced(self, n):
        self.until(r"(?s)(live load announced.*?){%d}" % n, self.rig.stdout)

    def decals(self, gen, decs, load):   # a set of the load, taken by the reader while the screen still shows the load before
        self.tap.publish(gen, image(gen, decs, FARM_NAMES, [d[0] for d in decs], load_seq=load), load_seq=load)
        self.until(r"decals: generation %d applied by the reader" % gen)

    def field(self, seq):
        at = len(self.rig.text())
        self.seq = seq
        self.rig.sec.write_camera(fx.synth_camera(frame=self.frame, grid_seq=seq))
        self.rig.tap(load_seq=seq)
        self.until(r"tap load seq %d read" % seq)
        return at

    def settled(self):   # three more seconds of the render thread, the bake-ahead done
        self.until(r"(?s)(terrain 1s:[^\n]*\n.*?){3}ahead_done=1", after=len(self.rig.text()))

    def end(self):
        assert self.rig.stop(self.p) == 0, self.rig.stdout()[-2000:]
        t = self.rig.text()
        assert fatal_calls_ok(self.rig.stdout()) and "LOUD: farmfields" not in t and decal_loud(t) == [], t[-3000:]
        return t


def fatal_calls_ok(stdout):
    return "result: fatal hook code" not in stdout


def last_set(text):
    """(generation, load, decals) of the set the residency uses."""
    return tuple(int(v) for v in re.findall(r"decals: set generation (\d+) \(load (\d+)\) in use: (\d+) decals", text)[-1])


def last_bakes(text):
    """{tile: (decals, set generation)} of each tile's last bake with decals."""
    return {(x, y): (n, g) for x, y, n, g, _ in traced_bakes(text)}


def server_fields(text, gen):
    """Farm decals the producer joined to the tap's set of this generation, the last time."""
    return int(re.findall(r"farmfields: tap set generation %d: \d+ decals, \d+ farm records dropped, (\d+) farm decals added" % gen, text)[-1])


@pytest.mark.parametrize("when", ["set_first", "field_first"])
def test_farm_fields_off_at_a_load_leave_the_picture(rig, tap, when):
    """ServerFarmFields 1 to 0 at a load of the same map. set_first is the game's order (#50787): the new set is joined while
    the producer is still there. Afterwards the set in use is the game's own and no tile keeps a bake with the server's."""
    h = FarmLoads(rig, tap, 1, "ServerFarmFields=0;LOAD")
    h.field(1)
    h.decals(1, [DEC_A], 1)
    h.until(r"farmfields: tap set generation 1: 1 decals, 0 farm records dropped, [1-9]\d* farm decals added")
    h.until(r"residency: bake-ahead complete")
    h.settled()
    with_server = set(last_bakes(rig.text()))
    assert len(with_server) > 2, with_server   # the server's fields lie on more tiles than the game's two decals
    h.announced(1)
    if when == "set_first":
        h.decals(2, [DEC_A, GAME_FARM], 2)
        at = h.field(2)
    else:
        at = h.field(2)
        h.decals(2, [DEC_A, GAME_FARM], 2)
    h.until(ACTS % 0)
    h.settled()
    t = h.end()
    new = t[at:]
    assert last_set(t) == (2, 2, 2), last_set(t)   # the tap's two records, its farm record among them, nothing else
    assert len(re.findall(REJOIN, t)) == 1 and re.search(REJOIN, new).groups() == ("2", "2"), re.findall(REJOIN, t)
    # every tile was baked again after it: 36, and the last bake of each that has decals holds the game's only
    raised = re.search(r"raised 36 tiles \(36 land\)", new)
    assert raised and raised.start() > re.search(ACTS % 0, new).start(), new[:3000]
    tail = new[raised.start():]
    assert re.search(r"decals: generation 2: its 36 land tiles re-baked", tail), tail[:3000]
    assert last_bakes(tail) == {(1, 1): (1, 2), (3, 3): (1, 2)}, last_bakes(tail)


def test_farm_fields_off_survive_a_load_without_a_set(rig, tap):
    """1 to 0 at load 2, which ends before its decal set comes (broken off, or back to the menu): nothing is joined with the
    old map's set. The tiles still hold the server's fields, so the next load pays, once; the one after it does nothing."""
    h = FarmLoads(rig, tap, 1, "ServerFarmFields=0;LOAD;LOAD;LOAD")
    h.field(1)
    h.decals(1, [DEC_A], 1)
    h.until(r"farmfields: tap set generation 1: 1 decals, 0 farm records dropped, [1-9]\d* farm decals added")
    h.until(r"residency: bake-ahead complete")
    h.announced(1)
    h.field(2)
    h.until(ACTS % 0)
    h.settled()
    assert not re.search(REJOIN, rig.text())
    h.announced(2)
    h.decals(2, [DEC_A, GAME_FARM], 3)
    h.field(3)
    h.until(REJOIN)
    h.announced(3)
    h.decals(3, [DEC_A, GAME_FARM], 4)
    at = h.field(4)
    h.settled()
    t = h.end()
    assert re.findall(REJOIN, t) == [("3", "2")], re.findall(REJOIN, t)
    assert last_set(t) == (3, 4, 2) and not re.search(REJOIN, t[at:]), last_set(t)
    assert last_bakes(t[re.search(REJOIN, t).start():]) == {(1, 1): (1, 3), (3, 3): (1, 3)}   # set 3 raised its two


def test_farm_fields_off_and_on_again_before_the_set(rig, tap):
    """1 to 0 at load 2, which gets no set, back to 1 at load 3: the server's fields, the game's record dropped."""
    h = FarmLoads(rig, tap, 1, "ServerFarmFields=0;LOAD;ServerFarmFields=1;LOAD")
    h.field(1)
    h.decals(1, [DEC_A], 1)
    h.until(r"farmfields: tap set generation 1: 1 decals, 0 farm records dropped, [1-9]\d* farm decals added")
    h.announced(1)
    h.field(2)
    h.until(ACTS % 0)
    h.announced(2)
    h.decals(2, [DEC_A, GAME_FARM], 3)
    h.field(3)
    h.until(ACTS % 1)
    h.until(r"farmfields: tap set generation 2: 2 decals, 1 farm records dropped, [1-9]\d* farm decals added")
    h.settled()
    t = h.end()
    assert last_set(t) == (2, 3, 1 + server_fields(t, 2)), last_set(t)
    assert len(re.findall(REJOIN, t)) == 1, re.findall(REJOIN, t)


def test_farm_fields_on_at_a_load(rig, tap):
    """The mirror, 0 to 1 at a load in the game's order: the producer made at the field hands over its own set; no tile is
    raised for nothing."""
    h = FarmLoads(rig, tap, 0, "ServerFarmFields=1;LOAD")
    h.field(1)
    h.decals(1, [DEC_A, GAME_FARM], 1)
    h.until(r"residency: bake-ahead complete")
    h.settled()
    h.announced(1)
    h.decals(2, [DEC_A], 2)   # at 1 the game lays out no fields
    h.field(2)
    h.until(r"farmfields: tap set generation 2: 1 decals, 0 farm records dropped, [1-9]\d* farm decals added")
    h.settled()
    t = h.end()
    assert last_set(t) == (2, 2, 1 + server_fields(t, 2)), last_set(t)
    assert not re.search(REJOIN, t) and not re.search(r"raised 36 tiles", t[t.index("acts from this load on"):])


def test_fields_under_roads_switched_in_play_reaches_the_set(rig, tap):
    """[Extras] FixFieldsOverRoads 0 to 1 in the running game (ticket 5670 makes the terrain's device objects again): the
    set the new residency takes is already joined with the new value; no set of the game follows."""
    opt = rig.tmp / "VP64Options.ini"
    opt.write_text("[Extras]\nFixFieldsOverRoads = 0\n", encoding="utf-8")
    inst = _install(rig.tmp, {"Assets/Gameplay/farm_types.xml": FARM_ALL_XML, **{"Assets/Decals/" + n: b"x" for n in
                              NAMES + ["crop_d.dds", "crop_h.dds", "blank_texture.dds"]}})
    p = start(rig, render_bake_install=str(inst), options_file=opt, test_live_at_ms="5000", test_live_set="FixFieldsOverRoads=1")
    cams = Cameras(rig)
    high = (GAME_FARM[0], 0.75, 0, (2, 3, 4), 2)   # over the routes' priority 0.7
    try:
        tap.publish(1, image(1, [DEC_A, high], FARM_NAMES, [DEC_A[0], high[0]]))
        assert tap.wait_ack(1) == 0
        rig.wait_log(r"decals: set generation 1 \(load 1\) in use: 2 decals", p=p)
        rig.wait_log(r"the terrain's device objects made again", p=p)
        rig.wait_next_second(p, 2)
    finally:
        cams.close()
    assert rig.stop(p) == 0
    t = rig.text()
    m = re.search(r"field cap totals: sets=(\d+) sets_capped=(\d+) fields_capped=(\d+)", t)
    assert m and m.groups() == ("1", "1", "1"), (m and m.group(0), t[-3000:])
    assert fatal_calls(rig.stdout()) == 0 and decal_loud(t) == [], decal_loud(t)


def test_decal_trace_and_loud_are_quiet_without_decals(rig, tap):
    """A set with no decal (an empty map): accepted, nothing re-baked, no bake carries decals, no LOUD line."""
    p = start(rig)
    cams = Cameras(rig)
    try:
        rig.wait_log(r"residency: bake-ahead complete", p=p)
        tap.publish(1, image(1, [], [], []))
        assert tap.wait_ack(1) == 0
        time.sleep(0.8)
        rig.wait_next_residency(p)   # ticket 0496: the run was a fixed 4 s
    finally:
        cams.close()
    assert rig.stop(p) == 0
    t = rig.text()
    assert traced_bakes(t) == [] and res_totals(t)["rebakes"] == 0, t[-2000:]
    assert decal_loud(t) == [], decal_loud(t)


# ---------------------------------------------------------------------------------------------------------------
# Ticket 0642: the decal textures read off the render thread (ResidencySourceConfig::decalLoad, C5_RENDER_DECAL_LOADER).
# The pipeline baker on the player's install (C5R_GAME_DIR, read-only) and 3401's Tiny tap (C5R_TINY_TAP, heights and
# material layer of a live load), one decal over the whole map with two of the install's road textures. Each mode's
# frame after the bake-ahead is dumped at the same camera: modes 0 (the bakes read), 1 (wait) and 2 (hold, the default)
# give the same bytes, and render_decals=0 another picture (the decal is in the frame).

def _release_setting(env, key):
    import importlib.util
    if env in os.environ:
        return Path(os.environ[env])
    spec = importlib.util.spec_from_file_location("c5_release_settings",
                                                  Path(__file__).resolve().parents[3] / "tools" / "release" / "settings.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    v = mod.get(key)
    return Path(v) if v is not None else Path("<%s not set: setting %s of tools/release/settings.py>" % (env, key))


GAME_DIR_0642 = _release_setting("C5R_GAME_DIR", "render_game_dir")
TINY_TAP_0642 = Path(os.environ.get("C5R_TINY_TAP", "D:/c5-64bit-work/3400/ref/C5H-3401-TINY_0008/armA/heightfield.c5hf"))
DUMP_AFTER = 20       # render_test_dump_after: the frame dumped is the 20th the server publishes
BURST = 40            # the camera blocks the test wrote before ticket 5679 (one each 25 ms), then it only waited
_nt = ctypes.WinDLL("ntdll")
_nt.NtSuspendProcess.argtypes = _nt.NtResumeProcess.argtypes = [ctypes.c_void_p]


def _feed_until_dump(r, p, camera, stall_s=0.0):
    """Ticket 5679: writes the same camera (a new frame id every 25 ms) until the server says it dumped its DUMP_AFTER-th
    published frame; returns (the dumped frame's id, the frame ids written). The server draws a camera once (a new frame
    id) and publishes nothing while the camera does not change, so the 40 blocks written before 5679 gave 20 published
    frames only if the render thread drew at least every second one: a render thread away for more than about 0.5 s of
    that second (5612's RULE A run 2, 2026-12-17: render.log took 21 s to write one line, then frames 1 and 40 alone were
    drawn) left it short of 20 for good, and the 60 s wait for the dump ran out on a server that was waiting for a camera.
    The bound is the server's progress, as 0496's wait_residency: it fails when no frame is published for WAIT_S (renderfx:
    60 s, 120 s under ASan; the frame block's drawsTotal and lastDrawnFrameId unchanged: a hung render thread), or when
    the run ends (its --seconds, 120 s, 240 s under ASan, as 0496's BOUND_S, is the bound of the whole run). stall_s: the slow path offline: the server process is suspended for
    stall_s from the 3rd block, through the rest of the 40 (the render thread away, as in 5612's run)."""
    rx = re.compile(r"test: dump of frame (\d+) to .* written")
    last, moved = None, time.monotonic()
    resume_at = None
    f = 0
    while True:
        f += 1
        r.sec.write_camera(camera(f))
        if stall_s and f == 3:
            assert _nt.NtSuspendProcess(p.h) == 0
            resume_at = time.monotonic() + stall_s
        time.sleep(0.025)
        if resume_at is not None and f >= BURST and time.monotonic() >= resume_at:
            assert _nt.NtResumeProcess(p.h) == 0
            resume_at = None
            moved = time.monotonic()   # the suspension is not the server's lack of progress
        if resume_at is not None or f % 4:
            continue
        ended = not p.alive()   # read before the log: a line written before the exit is seen
        m = rx.search(r.text())
        if m:
            return int(m.group(1)), f
        srv = r.frame.server()
        now = (srv["drawsTotal"], srv["lastDrawnFrameId"])
        if now != last:
            last, moved = now, time.monotonic()
        if ended or time.monotonic() - moved > fx.WAIT_S:
            why = "the process ended" if ended else "no frame published for WAIT_S %.0f s" % fx.WAIT_S
            raise TimeoutError("no frame dump after %d camera blocks: %s (draws %d, last drawn frame %d, unchanged for "
                               "%.1f s): %s" % (f, why, now[0], now[1], time.monotonic() - moved, r.text()[-2000:]))


def _loader_run(tmp, hidden_desktop, built, exe, mode, decals=1, stall_s=0.0, bad=None, fill=0):
    """One server run of the 0642 arm: returns (sha256 of the dumped frame, render.log text, the dumped frame's id).
    Ticket 5858: bad = {name: None (no such file) or its bytes (in a mod's folder)}: one decal per bad name over the good
    one's middle, at a higher priority, their names and records before the good one's, in a generation 2 after the good one's;
    fill: that many small good decals in the map's corner (the cost of a large set)."""
    import hashlib
    bad = bad or {}
    sub = tmp / ("m%s_d%d%s%s" % (mode, decals, "_stall" if stall_s else "", "_bad%d_%d" % (len(bad), fill) if bad or fill else ""))
    sub.mkdir()
    docs = sub / "docs"
    mod = docs / "My Games" / "Sid Meier's Civilization 5" / "MODS" / "(3) Wrong Entries"
    (mod if bad else mod.parent).mkdir(parents=True)
    for n, data in bad.items():
        if data is not None:
            (mod / n).write_bytes(data)
    old = {k: os.environ.get(k) for k in ("C5_DOCUMENTS", "C5_RENDER_DECAL_LOADER")}
    os.environ["C5_DOCUMENTS"] = str(docs)
    os.environ["C5_RENDER_DECAL_LOADER"] = str(mode)
    r = fx.Rig(sub, hidden_desktop, built, exe, "dl0642_%s_%d%s%s" % (mode, decals, "s" if stall_s else "", "b" if bad else ""))
    t = FakeDecalTap()
    try:
        import numpy as np
        payload = TINY_TAP_0642.read_bytes()
        w, h, X, Y = (int(x) for x in np.frombuffer(payload[8:24], dtype="<u4"))
        sx, sy, sz, ox, oy, water_z = struct.unpack_from("<6f", payload, 28)
        r.tap(load_seq=1, payload=payload, map_w=w, map_h=h)
        # a land spot near the map's centre whose 5 x 5 samples around are all land: the camera looks at it, one decal
        # of 4 x 4 tiles around it (the road textures stretched over it, uv 0..1)
        z = np.frombuffer(payload[128:128 + X * Y * 2], dtype="<u2").reshape(Y, X).astype(np.float64) * sz / 255.0
        land = z > water_z + 0.5
        ys, xs = np.nonzero(land[2:-2:16, 2:-2:16])
        ys, xs = ys * 16 + 2, xs * 16 + 2
        k = int(np.argmin((xs - X / 2) ** 2 + (ys - Y / 2) ** 2))
        cx, cy = int(xs[k]), int(ys[k])
        world = (0.0, 0.0, float(X), float(Y))
        rect = (float(max(cx - 128, 0)), float(max(cy - 128, 0)), float(min(cx + 128, X - 1)), float(min(cy + 128, Y - 1)))
        dec = (rect, 0.5, 0, (0, 1, 0xFFFFFFFF), 2)
        wx, wy, wz = cx * sx - ox, cy * sy - oy, float(z[cy, cx])
        view = fx.look_at_rh((wx, wy - 120, wz + 160), (wx, wy, wz), (0, 0, 1))

        def camera(f):
            c = fx.synth_camera(frame=f, samples=(X, Y))
            c.update({"view": list(view.ravel()) + [0.0] * 48, "camWorld": list(np.linalg.inv(view).ravel()), "ox": ox,
                      "oy": oy, "sx": sx, "sy": sy, "heightScale": sz})
            return c

        dump = sub / "frame.bin"
        secs = 240 if os.environ.get("C5_ASAN_LOG_DIR") else 120
        p = r.start_until(bound=secs, game_dir=GAME_DIR_0642, render_tiles="bake", render_decals=decals, render_fow=0,
                          render_overlay=0, render_ice=0, render_shadow=0, render_test_dump=str(dump),
                          render_test_dump_after=DUMP_AFTER)
        if decals:
            t.publish(1, image(1, [dec], NAMES, [rect], world=world, uv=True))
            assert t.wait_ack(1, timeout=60) == 0
            r.wait_log(r"decals: set generation 1 \(load 1\) in use", timeout=secs - 5, p=p)
        r.wait_log(r"residency: bake-ahead complete", timeout=secs - 5, p=p)
        if bad or fill:   # ticket 5858
            tiny = [((2.0 + i % 50, 2.0 + i // 50 % 50, 3.0 + i % 50, 3.0 + i // 50 % 50), 0.4, 0,
                     (len(bad), len(bad) + 1, 0xFFFFFFFF), 2) for i in range(fill)]
            over = [((rect[0] + 32, rect[1] + 32, rect[2] - 32, rect[3] - 32), 0.9, 0, (len(bad), k, len(bad) + 1), 2)
                    for k in range(len(bad))]
            one = (rect, 0.5, 0, (len(bad), len(bad) + 1, 0xFFFFFFFF), 2)
            t.publish(2, image(2, over + tiny + [one], list(bad) + NAMES, [rect], world=world, uv=True))
            assert t.wait_ack(2, timeout=60) == 0
            r.wait_log(r"decals: generation 2: its \d+ land tiles re-baked|LOUD: decals cannot install", timeout=secs - 5, p=p)
        r.wait_residency(fx.ahead_done, timeout=secs - 5, p=p)
        # the same camera in every arm; the dump is the 20th published frame (ticket 5679: fed until it is written)
        dumped, written = _feed_until_dump(r, p, camera, stall_s)
        print("0642 mode %s decals %d%s: frame %d dumped after %d camera blocks"
              % (mode, decals, " stall %.1f s" % stall_s if stall_s else "", dumped, written))
        assert r.stop(p) == 0, r.stdout()[-2000:]
        return hashlib.sha256(dump.read_bytes()).hexdigest(), r.text(), dumped
    finally:
        t.close()
        r.close()
        for k, v in old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v


def _loader_inputs():
    if not GAME_DIR_0642.joinpath("Assets").exists():
        pytest.fail("C5R_GAME_DIR %s has no Assets/ (the install, read-only)" % GAME_DIR_0642)
    if not TINY_TAP_0642.exists():
        pytest.fail("C5R_TINY_TAP %s missing (3401's Tiny tap with the material layer)" % TINY_TAP_0642)


def test_decal_loader_modes_draw_the_same_frame(tmp_path, hidden_desktop, built, exe):
    _loader_inputs()
    runs = {m: _loader_run(tmp_path, hidden_desktop, built, exe, m) for m in (0, 1, 2)}
    plain, _, _ = _loader_run(tmp_path, hidden_desktop, built, exe, 2, decals=0)
    for m, (hsh, text, _) in runs.items():
        print("0642 mode %d: frame sha256 %s" % (m, hsh))
        assert decal_loud(text) == [], decal_loud(text)
        first = re.findall(r"pipeline: (?:first use|slow bake): .*?\((\d+) decal textures loaded\)", text)
        loaded = sum(int(x) for x in first)
        if m == 0:
            assert "read by the bakes on the render thread (C5_RENDER_DECAL_LOADER=0" in text, text[:3000]
            assert loaded >= 1, first   # the bakes read the road textures themselves
        else:
            assert re.search(r"read off the render thread by the decal pass's loader, mode %d" % m, text), text[:3000]
            assert loaded == 0, first   # no bake read a decal texture
    assert runs[0][0] == runs[1][0] == runs[2][0], {m: r[0] for m, r in runs.items()}
    assert plain != runs[2][0], "the decal is not in the dumped frame: the comparison would prove nothing"


def test_decal_loader_frame_dump_after_a_stalled_render_thread(tmp_path, hidden_desktop, built, exe):
    """Ticket 5679, the slow path of 5612's RULE A run 2 offline: the server process suspended for 3 s from the 3rd of the
    40 camera blocks the test wrote before 5679 (the render thread away, as a 21 s write of render.log held it): fewer than
    20 frames are published by the 40th block, so a test that stopped writing there never saw its dump. Fed until the dump,
    the dumped frame comes after the 40th block and equals the frame of the same mode without the stall (the frame does
    not depend on which frame id was the 20th published)."""
    _loader_inputs()
    hsh, text, dumped = _loader_run(tmp_path, hidden_desktop, built, exe, 1, stall_s=3.0)
    assert dumped > BURST, "the stall did not hold the render thread over the old 40 blocks (frame %d dumped)" % dumped
    assert decal_loud(text) == [], decal_loud(text)
    ref, _, _ = _loader_run(tmp_path, hidden_desktop, built, exe, 1)
    assert hsh == ref, (hsh, ref)


def _dds(w, h, depth=0, body=b""):
    """A DXT1 .dds header (depth: a volume texture) and its bytes."""
    caps2 = 0x200000 if depth else 0
    return (b"DDS " + struct.pack("<7I44x", 124, 0x81007 | (0x800000 if depth else 0), h, w, 8, depth, 1) +
            struct.pack("<2I4s5I", 32, 4, b"DXT1", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, caps2, 0, 0, 0) + body)


# ticket 5858: no such file; files that are there: not a .dds, empty, cut short, a volume texture, a size BC1 cannot have
BAD_5858 = {"no_such_decal_5858.dds": None, "garbage_5858.dds": b"not a texture" * 40, "empty_5858.dds": b"",
            "cut_5858.dds": _dds(64, 64, body=b"\0" * 100), "volume_5858.dds": _dds(4, 4, 4, b"\0" * 32),
            "odd_5858.dds": _dds(6, 6, body=b"\0" * 32)}


def test_a_left_out_decal_leaves_the_frame_of_the_others(tmp_path, hidden_desktop, built, exe):
    """Ticket 5858: six bad decals (BAD_5858) over a good one, their records and names first (a hole in either table would
    move the good decal's). The frame is, byte for byte, the frame of the good decal alone: the bad ones draw nothing, the
    others draw as if they had never been there. Before 5858 the name without a file ended the game, and a file that does not
    decode failed every bake of the tiles under it. The default mode (2, hold)."""
    _loader_inputs()
    ref, text, _ = _loader_run(tmp_path, hidden_desktop, built, exe, 2)
    assert decal_loud(text) == [], decal_loud(text)
    bad = BAD_5858
    hsh, text, _ = _loader_run(tmp_path, hidden_desktop, built, exe, 2, bad=bad)
    assert "decals cannot install" not in text, decal_loud(text)
    lines = left_out(text)
    assert len(lines) == len(bad) and decal_loud(text) == lines, decal_loud(text)
    for n in bad:
        assert sum("texture '%s'" % n in ln for ln in lines) == 1, lines
    assert ", %d decals left out (ticket 5858)" % len(bad) in text
    assert sum("is there but cannot be read or decoded (" in ln for ln in lines) == len(bad) - 1, lines
    assert hsh == ref, "the frame is not the good decal's alone"


@pytest.mark.parametrize("n", [2300, 8100])
def test_left_out_decals_in_a_large_set(tmp_path, hidden_desktop, built, exe, n):
    """Ticket 5858: the sizes of the owner's saves (about 2,300 and 8,100 decals): generation 1 one good decal, generation 2 n
    more and the bad ones. Prints what the render thread spent on each set (the "in use" line)."""
    _loader_inputs()
    bad = BAD_5858
    for b in ({}, bad):
        _, text, _ = _loader_run(tmp_path, hidden_desktop, built, exe, 2, bad=b, fill=n)
        assert len(left_out(text)) == len(b) and decal_loud(text) == left_out(text), decal_loud(text)
        m = re.search(r"set generation 2 \(load 1\) in use: (\d+) decals.*? ([\d.]+) ms(.*)", text)
        assert int(m.group(1)) == n + 1 + len(b), m.group(0)
        print("5858 cost: %s" % m.group(0))
