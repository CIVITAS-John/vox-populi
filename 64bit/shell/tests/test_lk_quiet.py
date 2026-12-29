"""Ticket 5947: which held frame and which missing fog mask the composite writes LOUD (shell/composite/lk_quiet.h).
Ticket 5949: how many lines a module of the composite writes (shell/composite/log_lines.h), and that every module uses it.

Runs lk_quiet_test.exe (shell/tests/lk_quiet_test.cpp, built by shell\\build.cmd): the hold after a load quiet within its
bound and LOUD beyond it, a hold in play LOUD at once and then once a second, a second load during a hold; the mask back
in time quiet, never back LOUD once, a sleep and a game without map frames no fault. The live cases are in
test_lockstep.py and test_fow_models.py. Skipped counts as failed (conftest.py).
"""
import re
import subprocess
from pathlib import Path

import pytest


def test_lk_quiet_unit(built):
    exe = built / "lk_quiet_test.exe"
    if not exe.exists():
        pytest.fail("lk_quiet_test.exe missing in %s: rebuild with shell\\build.cmd" % built)
    p = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
    assert p.returncode == 0, p.stdout + p.stderr
    m = re.search(r"lk_quiet_test: OK (\d+) checks", p.stdout)
    assert m and int(m.group(1)) >= 55, p.stdout


COMPOSITE = Path(__file__).resolve().parents[1] / "composite"
MODULES = ("bake_tap", "cut_tap", "decal_tap", "forest_tap", "fow_models", "ice_tap", "minimap_copy", "overlay_tap", "shadow_tap", "water_tap")


@pytest.mark.parametrize("name", MODULES)
def test_a_module_has_no_log_count_of_its_own_and_no_fault_counted_as_ordinary(name):
    """Ticket 5949: the macro of a module's ordinary lines ends at its limit; a line that says LOUD, FAILED %s or REFUSED: written
    with it is lost after that, as it was in these ten modules."""
    src = (COMPOSITE / (name + ".cpp")).read_text(encoding="utf-8")
    assert '#include "log_lines.h"' in src and "vplines::ModuleLog" in src
    macros = re.findall(r"#define (\w+)\(\.\.\.\) do \{.*\.Ordinary\(", src)
    assert macros, "no ordinary macro found: this check would pass empty"
    assert not re.search(r"\blogs\w* *(<|\+\+)|g_\w*[lL]ogs(\+\+)? *<", src)
    if name != "minimap_copy":   # its faults hold until another load or server epoch, never for the process
        assert "g_lines.OffForGood()" in src, "the line that ends the module for good may be lost to the bound"
    if "g_lastLoud" in src:      # a repeat of the last text is dropped: a text the bound left out must not count as said
        assert re.search(r"g_lastLoud\[0\] = 0;   // left out by the bound", src)
    for m in macros:
        bad = re.findall(r'\b%s\("[^"]*(?:LOUD|FAILED|REFUSED:)[^"]*"' % m, src)
        assert not [b for b in bad if "test world" not in b], bad
