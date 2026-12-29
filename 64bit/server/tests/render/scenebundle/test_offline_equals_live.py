"""Task 3905 (epic 0301): the standing check "offline equals live" (P1) on the scene library's recorded bundles.

For every bundle in the library (C5_SCENE_LIBRARY, default F:/c5-64bit-work/scene-library/bundles; one folder per bundle,
read in place, nothing written there), runs the player

    sceneshot.exe --bundle B --out TMP --dumped --compare --no-pictures [--adapter bundle]

and asserts exit 0, the last line "sceneshot: OK ...", one COMPARE line per dumped frame with depth EQUAL, and every shot
in sceneshot.json compared and within the tolerance. The tolerance is the MC's accepted standing tolerance 1:1 (MC #1403,
2026-11-15: at most 1 colour pixel per frame, at most 1 in any channel; depth always byte-equal), because the water drawn
over the overlay is not bit-stable run to run; it goes back to 0:0 (equal bytes) when follow-up 0336 lands.
C5_P1_TOLERANCE (PIXELS:DELTA) overrides it. The tolerance in force is printed (run pytest with -s to see it) and named in
every assertion message (contract section 16). It runs again whenever a bundle is
recorded again (3904's recorder, 3906's runs). A missing player, a missing library or a library without a bundle FAILS:
a skip counts as failed (COMMON 9). Runs on the machine of the bundle's adapter (the player picks it by the manifest;
another adapter is not P1 and the player exits 7 NoDevice). A bundle named in KNOWN_GAPS (a dated note of one recording
whose expectation a merged change moved, ticket 5176) has its frames before the note's frame checked as above and is then
reported xfailed with the note; the re-record that ends the gap removes the entry.

    set C5_SCENESHOT_EXE=C:\\c5-64bit-work\\0301\\3905\\ss\\bin\\sceneshot.exe
    python -I -m pytest server/tests/render/scenebundle/test_offline_equals_live.py -q -s -p no:cacheprovider
"""
import json
import os
import subprocess
from pathlib import Path

import pytest

LIBRARY = Path(os.environ.get("C5_SCENE_LIBRARY", "F:/c5-64bit-work/scene-library/bundles"))
ACCEPTED = "1:1"   # MC #1403 (2026-11-15); back to "0:0" when 0336 (water over overlay not bit-stable) lands
TOLERANCE = os.environ.get("C5_P1_TOLERANCE", ACCEPTED)
MODEL_GEOM_GAP = "gap: models: CPU-built meshes"   # ticket 4883: sb::kModelGeomNote (srv_scene_bundle.h), its exact prefix
TOLERANCE_NOTE = "tolerance %s (%s; the MC's standing tolerance is %s, MC #1403, back to 0:0 when 0336 lands)" % (
    TOLERANCE, "C5_P1_TOLERANCE" if "C5_P1_TOLERANCE" in os.environ else "default", ACCEPTED)
# Dated gap notes of single recordings whose expectation a merged change moved (the MC's choice, 5176, 2026-12-04): keyed on
# the bundle's exact folder name, so a re-recorded bundle (another name) is never hidden. Every dumped frame before
# from_frame is still checked (tolerance, depth); the bundle is then reported xfailed with the note, never a pass or a
# skip. The re-record follow-up removes its entry. An entry with "all_frames": True (5461's HUGE_0350 case) has from_frame
# = the first dumped frame and no frame before it; every other check stays.
KNOWN_GAPS = {
    # 5186's C5H-0742-OVERTAKE_0009_20261209-174350_workstation entry (from frame 1508) was removed by 5486 (2026-12-11):
    # the bundle was recorded again on main c7c177b65 (C5H-0742-OVERTAKE_0009_20261211-123354_workstation, 9/9 byte-equal).
    # 5461's C5H-0301-HUGE_0350_20261122-124422_workstation entry ("all_frames") was removed by 5492 (2026-12-11): the
    # bundle was recorded again on main c7c177b65 (C5H-0301-HUGE_0350_20261211-122643_workstation, 8/8 byte-equal).
    # 5391's C5H-0742-OVERTAKE_0009_20261211-123354_workstation entry (from frame 1466) was removed by 5505 (2026-12-12):
    # the bundle was recorded again on main 9a06e41b6 (C5H-0742-OVERTAKE_0009_20261212-045153_workstation).
    "C5H-5678-RIDERKILL_0009_20261220-113010_workstation": {
        "from_frame": 1509, "ticket": "5576", "date": "2026-12-22",
        "why": "CombatParams::rider_stand_by_turn: each rider stands by its turn and rides on in time (KB 18.131)",
        "proof": "render/evidence/0042/5576/gap/rulea-switch-off.txt: switch off byte-equal 30 of 30 frames, on differs from frame 1509",
        "remove": "a re-record of the bundle with the merged server removes this entry"},
    "C5H-0742-OVERTAKE_0009_20261216-123929_workstation": {
        "from_frame": 1562, "ticket": "5528", "date": "2026-12-22",
        "why": "CombatParams::walk_home_by_shape (library only, no render_config key, so on here too): the survivors of its two melees walk "
               "home to stock's places (KB 18.136)",
        "proof": "render/evidence/0042/5528/rulea-switch-off.txt: switch off byte-equal 9 of 9 frames, on differs from frame 1562",
        "remove": "a re-record of the bundle with the merged server (ticket 5960) removes this entry"},
}


def bundles():
    if not LIBRARY.is_dir():
        return ["<no library at %s>" % LIBRARY]
    found = sorted(p.name for p in LIBRARY.iterdir() if (p / "scene.json").is_file())
    return found or ["<no bundle in %s>" % LIBRARY]


def player():
    exe = os.environ.get("C5_SCENESHOT_EXE", "")
    assert exe and Path(exe).is_file(), "C5_SCENESHOT_EXE must name the built sceneshot.exe (server/tools/sceneshot/build_sceneshot.py)"
    return exe


@pytest.mark.parametrize("bundle", bundles())
def test_offline_equals_live(bundle, tmp_path):
    assert not bundle.startswith("<"), bundle   # no library or no bundle: FAIL, never skip
    b = LIBRARY / bundle
    scene = json.loads((b / "scene.json").read_text(encoding="utf-8"))
    dumped = scene["frames"]["dumped"]
    assert len(dumped) >= 2, "a bundle needs at least two dumped frames (done item 1): %s" % dumped
    # ticket 4883: a bundle whose recorder noted the CPU-built meshes it could not record (ticket 4879's geometry section,
    # no bundle member yet) cannot replay equal to live; keyed on that exact note, never on the bundle's name. Reported as
    # xfailed with the note (not a skip: run_all counts a skip as failed, COMMON 9; never a pass).
    gaps = [n for n in scene.get("version_notes", []) if n.startswith(MODEL_GEOM_GAP)]
    if gaps:
        pytest.xfail("%s: not P1 (offline cannot equal live): %s" % (bundle, gaps[0]))
    tol = TOLERANCE
    print("test_offline_equals_live: %s: %s" % (bundle, TOLERANCE_NOTE))
    cp = subprocess.run([player(), "--bundle", str(b), "--out", str(tmp_path), "--dumped", "--compare", "--no-pictures", "--tolerance", tol],
                        capture_output=True, text=True, errors="replace", timeout=3600, creationflags=0x08000000)
    out = TOLERANCE_NOTE + "\n" + cp.stdout + cp.stderr
    lines = [ln for ln in (cp.stdout + cp.stderr).splitlines() if ln.strip()]
    gap = KNOWN_GAPS.get(bundle)
    if gap:   # 5176: a dated gap note of this one recording; the frames before it still checked, then xfailed with the note
        start = gap["from_frame"]
        assert cp.returncode in (0, 10), out   # 10 = kDiffers (sceneshot.h); any other failure stays a failure
        compares = {int(ln.split()[3]): ln for ln in lines if ln.startswith("sceneshot: COMPARE frame ")}
        assert sorted(compares) == sorted(dumped), out
        res = json.loads((tmp_path / "sceneshot.json").read_text(encoding="utf-8"))
        assert res["same_adapter"] is True, res
        shots = {s["frame_id"]: s for s in res["shots"]}
        assert sorted(shots) == sorted(dumped), res
        before = [f for f in dumped if f < start]
        # 'all_frames': True (5461's HUGE_0350 case, 5186, 2026-12-11): the change moves the recording from its first
        # dumped frame, so from_frame must be that frame and no frame before it is left to check; for that entry only.
        if gap.get("all_frames"):
            assert start == min(dumped), "an all_frames entry's from_frame %d must be the first dumped frame %d" % (start, min(dumped))
        else:
            assert before, "the gap note's from_frame %d leaves no frame checked" % start
        assert all("depth EQUAL" in compares[f] for f in before), out
        assert all(shots[f]["compared"] and shots[f]["within_tolerance"] and shots[f]["depth_equal"] for f in before), res
        moved = [f for f in dumped if f >= start and not (shots[f]["within_tolerance"] and shots[f]["depth_equal"])]
        assert moved, "%s: no frame from %d differs any more: remove its KNOWN_GAPS entry (%s)" % (bundle, start, gap["remove"])
        pytest.xfail("%s: gap note %s (ticket %s): %d frame(s) from frame %d differ (%d-%d), %d frame(s) before it equal: %s; "
                     "proof: %s; %s" % (bundle, gap["date"], gap["ticket"], len(moved), start, moved[0], moved[-1], len(before),
                                        gap["why"], gap["proof"], gap["remove"]))
    assert cp.returncode == 0, out
    assert lines and lines[-1].startswith("sceneshot: OK %d shot(s), each " % len(dumped)), out
    compares = [ln for ln in lines if ln.startswith("sceneshot: COMPARE frame ")]
    assert len(compares) == len(dumped), out
    assert all("depth EQUAL" in ln for ln in compares), out
    if tol == "0:0":
        assert all("colour EQUAL" in ln for ln in compares), out
    res = json.loads((tmp_path / "sceneshot.json").read_text(encoding="utf-8"))
    assert res["same_adapter"] is True, res
    assert sorted(s["frame_id"] for s in res["shots"]) == sorted(dumped), res
    assert all(s["compared"] and s["within_tolerance"] and s["depth_equal"] for s in res["shots"]), res


def test_missing_bundle_fails(tmp_path):
    """A bundle that is not there fails with the checker's NoManifest (21), never a skip, and writes nothing."""
    out = tmp_path / "out"
    cp = subprocess.run([player(), "--bundle", str(tmp_path / "no_such_bundle"), "--out", str(out), "--dumped", "--compare",
                         "--tolerance", TOLERANCE], capture_output=True, text=True, errors="replace", timeout=600, creationflags=0x08000000)
    lines = [ln for ln in (cp.stdout + cp.stderr).splitlines() if ln.strip()]
    assert cp.returncode == 21, lines
    assert any(ln.startswith("scenebundle: REFUSED NoManifest") for ln in lines), lines
    assert lines[-1].startswith("sceneshot: FAILED 21 NoManifest: no bundle at"), lines
    assert not out.exists(), "a refused bundle created --out"
