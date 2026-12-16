"""Ticket 5496: upstream #13689 (JohnsterID, merged 2026-12-11) as the fix of the patch's own making 'eui-unitflags-gone'
(tools/installer/vp_own_fixes.py): VP's EUI compatibility UnitFlagManager.lua skips flag updates for a unit that is
already gone. Written for Release-5.5.1 and NOT shipped (its 'shipped' is False): its guard calls unit:IsNone(), which
the DLL of Release-5.5.1 and of the x64 pin answers by reading Lua stack index 0 (research/06-tooling-and-workflows/
installer-notes.md section 30). Own code (GPL-3.0-or-later), ticket 5496, 2026-12-11.

    python -I -X utf8 tools/installer/tests/test_vp_own_fixes_unitflags.py -v

No Lua runtime is needed (the checks are on the text), so it runs under `python -I` with the installer suite. The
release's file is read from the Community-Patch-DLL clone (C5_VP_CLONE, default ~/Documents/GitHub/Community-Patch-DLL),
read only; a missing clone or tag is a failure, not a skip.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_own_fixes  # noqa: E402
import vp_lua_fixes  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path.home() / 'Documents' / 'GitHub' / 'Community-Patch-DLL'))
FIX_ID = 'eui-unitflags-gone'
PATH = '(3a) VP - EUI Compatibility Files/LUA/UnitFlagManager.lua'
GONE = 'unit:IsNone() or unit:IsDead()'


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


def body(text, head):
    """The lines of the function that starts with the line `head`, up to its closing `end` at column 0."""
    start = text.index(head + '\n')
    end = text.index('\nend', start)
    return text[start:end]


class TestTheFix(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fix = vp_own_fixes.by_id(FIX_ID, 'Release-5.5.1')
        cls.blob = git_show('Release-5.5.1', PATH)
        cls.release = cls.blob.decode('utf-8')
        cls.fixed = vp_own_fixes.apply(cls.fix, cls.blob).decode('utf-8')

    def test_written_for_release_5_5_1_only(self):
        self.assertEqual([f['release'] for f in vp_own_fixes.OWN_FIXES if f['id'] == FIX_ID], ['Release-5.5.1'])
        self.assertEqual(self.fix['path'], PATH)

    def test_finish_move_returns_for_a_gone_unit_before_any_other_unit_call(self):
        b = body(self.fixed, 'local function FinishMove( flag )')
        self.assertNotIn(GONE, body(self.release, 'local function FinishMove( flag )'))
        guard = b.index('\tif ' + GONE + ' then\n\t\treturn\n\tend\n')
        self.assertLess(b.index('\tlocal unit = flag.m_Unit\n'), guard)
        self.assertLess(guard, b.index('unit:GetTransportUnit()'))
        # the first unit method called is the guard's
        self.assertEqual(re.findall(r'\bunit:(\w+)\(', b)[:3], ['IsNone', 'IsDead', 'GetTransportUnit'])

    def test_finish_move_skips_a_gone_old_carrier(self):
        b = body(self.fixed, 'local function FinishMove( flag )')
        check = '\t\tif flag.m_TransportUnit and not flag.m_TransportUnit:IsNone() then\n'
        self.assertEqual(b.count(check), 1)
        self.assertLess(b.index(check), b.index('flag.m_TransportUnit:GetOwner()'))

    def test_update_flag_type_returns_for_a_gone_unit(self):
        b = body(self.fixed, 'function UpdateFlagType( flag )')
        self.assertNotIn(GONE, body(self.release, 'function UpdateFlagType( flag )'))
        guard = b.index('\tif ' + GONE + ' then\n\t\treturn\n\tend\n')
        self.assertLess(guard, b.index('\tlocal textureName, maskName\n'))
        self.assertEqual(re.findall(r'\bunit:(\w+)\(', b)[:2], ['IsNone', 'IsDead'])

    def test_position_handler_asks_before_the_plot(self):
        new = ('\t\t\tlocal unit = flag.m_Unit\n'
               '\t\t\tif not unit:IsNone() and not unit:IsDead() and unit:GetPlot() ~= plot then\n')
        self.assertEqual(self.fixed.count(new), 1)
        self.assertNotIn('flag.m_Unit:GetPlot()', self.fixed)
        self.assertEqual(self.release.count('\t\t\tlocal targetPlot = flag.m_Unit:GetPlot()\n'), 1)

    def test_applies_once_only(self):
        # each guard once in the fixed file, and the fixed file refused as input: a second run cannot add a guard twice
        self.assertEqual(self.fixed.count(GONE), 2)
        self.assertEqual(self.fixed.count('not unit:IsNone() and not unit:IsDead()'), 1)
        self.assertEqual(self.fixed.count('flag.m_TransportUnit:IsNone()'), 1)
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(self.fix, self.fixed.encode('utf-8'))
        # every edit's old text is gone after the fix, so not one edit can match again
        for i, (old, _) in enumerate(self.fix['edits']):
            self.assertEqual(self.release.count(old), 1, f'edit {i + 1}')
            self.assertEqual(self.fixed.count(old), 0, f'edit {i + 1}')

    def test_the_edits_are_the_only_change(self):
        back = self.fixed
        for old, new in reversed(self.fix['edits']):
            self.assertEqual(back.count(new), 1)
            back = back.replace(new, old)
        self.assertEqual(back, self.release)
        self.assertNotIn('\r', self.fixed)


class TestNotShipped(unittest.TestCase):
    """The guard needs a DLL whose Unit.IsNone reads its own argument (upstream #13776's GetInstance(L, 1, false)). Until
    the pin has that, no installer carries the fix: no release ships it and the table has no row of it."""

    def test_no_release_ships_it(self):
        self.assertIs(vp_own_fixes.by_id(FIX_ID, 'Release-5.5.1').get('shipped', True), False)
        for release in vp_lua_fixes.RELEASES:
            ids = [i for f in vp_own_fixes.for_release(release) for i in f['id'].split(vp_own_fixes.JOIN)]
            self.assertNotIn(FIX_ID, ids, release)

    def test_no_table_row(self):
        rows = vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
        self.assertEqual([r for r in rows if FIX_ID in (r.get('own') or '').split(vp_own_fixes.JOIN)], [])
        self.assertEqual([r for r in rows if r['path'] == 'LUA/UnitFlagManager.lua'], [])


if __name__ == '__main__':
    unittest.main()
