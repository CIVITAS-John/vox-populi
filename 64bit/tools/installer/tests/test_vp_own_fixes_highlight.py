"""Ticket 5476 (D411): the patch's own changes for EUI's Highlight Building Bonuses (tools/installer/vp_own_fixes.py,
'highlight-bonuses-cityview', 'highlight-bonuses-options', 'highlight-bonuses-text'): the option reads as on unless the
player turned it off, a 0 stored before is switched on ONCE per profile (the mark key VP64HighlightBuildingBonusesOnce
in EUI's store), a later off is kept, and the tooltip loses its crash warning. Own code (GPL-3.0-or-later), impl-5476,
2026-12-11.

    python -X utf8 tools/installer/tests/test_vp_own_fixes_highlight.py -v      (plain python: lupa is in the user site)

Not `python -I`: lupa (the Lua 5.1 VM for Python) is in the user site; a missing lupa is a failure, not a skip. The
release tests read Vox Populi's files from the Community-Patch-DLL clone (C5_VP_CLONE, no default
since ticket 5625), read only; a missing clone or tag is a failure too.

What the Lua tests prove: EUI's store (Modding.OpenUserData) is a stand-in: a table shared by both files, as the game
shares the one database `ModUserData/Enhanced User Interface Options-1.db`; SetValue of a boolean stores 1 or 0 as the
game does (an OK in EUI's options writes every box as int 0/1: c5h-a's database, 2026-12-11). The edited lines of each
file run as the file runs them at load (CityView.lua's globals; OptionsMenu.lua's file level, then its
UpdateGameOptionsDisplay line). A store across a removal and a reinstall is the same store: the files do not change it
back (the removal puts back VP's files only).
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

import lupa.lua51 as lupa51  # no importorskip: a missing lupa is a failure

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_own_fixes  # noqa: E402
import vp_lua_fixes  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625: no default
IDS = ('highlight-bonuses-cityview', 'highlight-bonuses-options', 'highlight-bonuses-text')
FIX = {i: vp_own_fixes.by_id(i, 'Release-5.5.1') for i in IDS}
# ticket 6022: the city view's change shares its file's row with upstream #13932's: the row's fix is the joined one
ROW_IDS = ('highlight-bonuses-cityview+eui-courthouse',) + IDS[1:]
KEY, MARK = 'HighlightBuildingBonuses', 'VP64HighlightBuildingBonusesOnce'

(CV_OLD, CV_NEW), = FIX['highlight-bonuses-cityview']['edits']
(OPEN_OLD, OPEN_NEW), (BOX_OLD, BOX_NEW) = FIX['highlight-bonuses-options']['edits']
(TIP_OLD, TIP_NEW), = FIX['highlight-bonuses-text']['edits']

MOCKS = r"""
store = {}
local function put(name, value)
  if value == true then value = 1 elseif value == false then value = 0 end
  store[name] = value
end
Modding = { OpenUserData = function(name, version)
  assert(name == "Enhanced User Interface Options" and version == 1, "another store: " .. tostring(name))
  return { GetValue = function(n) return store[n] end, SetValue = put }
end }
checked = nil
Controls = { HighlightBuildingBonusesCheckbox = {
  SetCheck = function(self, v) checked = v end,
  IsChecked = function(self) return checked end } }
"""


class Profile:
    """One player's EUI store in one Lua state: the files run on it in turn, as the game loads them."""

    def __init__(self, stored=None):
        self.rt = lupa51.LuaRuntime()
        self.rt.execute(MOCKS)
        for k, v in (stored or {}).items():
            self.rt.globals().store[k] = v
        self._load = self.rt.eval('function(code, name) local fn, e = loadstring(code, "=" .. name); '
                                  'if not fn then error(e) end; return fn end')

    def store(self):
        s = self.rt.globals().store
        return {k: s[k] for k in (KEY, MARK) if s[k] is not None}

    def city_view(self, line=None):
        """CityView.lua's globals (the release's or the fixed lines): what the City View's hover will use."""
        code = ('local g_options = Modding.OpenUserData( "Enhanced User Interface Options", 1)\n'
                + (line if line is not None else CV_NEW) + 'return g_isHighlightBuildingBonuses\n')
        return bool(self._load(code, 'CityView.lua')())

    def options(self, open_line=None, box_line=None):
        """OptionsMenu.lua's file level and its UpdateGameOptionsDisplay line: whether the box is shown ticked."""
        code = ((open_line if open_line is not None else OPEN_NEW)
                + 'function UpdateGameOptionsDisplay()\n' + (box_line if box_line is not None else BOX_NEW) + 'end\n'
                + 'UpdateGameOptionsDisplay()\nreturn checked\n')
        return bool(self._load(code, 'OptionsMenu.lua')())

    def press_ok(self):
        """OptionsMenu.lua's OnOK line for this box: the box's state saved."""
        self._load('local EUI_options = Modding.OpenUserData( "Enhanced User Interface Options", 1)\n'
                   'EUI_options.SetValue( "HighlightBuildingBonuses", Controls.HighlightBuildingBonusesCheckbox:IsChecked() )\n',
                   'OptionsMenu.lua')()

    def untick(self):
        self.rt.globals().checked = False


class TestDefaultAndOnce(unittest.TestCase):
    def test_the_release_lines_read_a_fresh_profile_as_off(self):
        p = Profile()
        self.assertFalse(p.city_view(CV_OLD))
        self.assertFalse(p.options(OPEN_OLD, BOX_OLD))
        self.assertEqual(p.store(), {})

    def test_a_fresh_profile_is_on_in_both_places(self):
        for first in ('city_view', 'options'):
            with self.subTest(first=first):
                p = Profile()
                self.assertTrue(getattr(p, first)())
                self.assertTrue(p.options())
                self.assertTrue(p.city_view())
                self.assertEqual(p.store(), {MARK: 1}, 'a fresh profile gets the mark only; the option stays unset')

    def test_a_stored_0_is_switched_on_once_by_whichever_file_runs_first(self):
        for order in (('city_view', 'options'), ('options', 'city_view')):
            with self.subTest(order=order):
                p = Profile({KEY: 0})
                self.assertTrue(getattr(p, order[0])())
                self.assertEqual(p.store(), {KEY: 1, MARK: 1})
                self.assertTrue(getattr(p, order[1])())
                self.assertEqual(p.store(), {KEY: 1, MARK: 1})

    def test_a_later_off_is_kept_at_every_load_and_after_a_reinstall(self):
        p = Profile({KEY: 0})
        self.assertTrue(p.options())            # switched on once
        p.untick()
        p.press_ok()                            # the player turns it off afterwards
        self.assertEqual(p.store(), {KEY: 0, MARK: 1})
        for _ in range(3):                      # later loads; a removal and a reinstall leave the store as it is
            self.assertFalse(p.city_view())
            self.assertFalse(p.options())
        self.assertEqual(p.store(), {KEY: 0, MARK: 1})

    def test_a_stored_1_stays_and_ok_keeps_it(self):
        p = Profile({KEY: 1})
        self.assertTrue(p.city_view())
        self.assertTrue(p.options())
        p.press_ok()
        self.assertEqual(p.store(), {KEY: 1, MARK: 1})

    def test_a_marked_profile_with_0_is_never_switched(self):
        p = Profile({KEY: 0, MARK: 1})
        self.assertFalse(p.options())
        self.assertFalse(p.city_view())
        self.assertEqual(p.store(), {KEY: 0, MARK: 1})

    def test_mutation_without_the_mark_is_caught(self):
        # a switch-on that forgets the mark would switch a later off on again at the next load
        broken = CV_NEW.replace('\tg_options.SetValue( "VP64HighlightBuildingBonusesOnce", 1 )\n', '')
        self.assertNotEqual(broken, CV_NEW)
        p = Profile({KEY: 0, MARK: None})
        p.city_view(broken)
        p.rt.globals().store[KEY] = 0           # the player's later off
        self.assertTrue(p.city_view(broken), 'the stand-in does not see a second switch-on')

    def test_mutation_reading_unset_as_off_is_caught(self):
        broken = BOX_NEW.replace('~= 0', '== 1')
        self.assertFalse(Profile().options(box_line=broken))


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


class TestOnTheRelease(unittest.TestCase):
    table = vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']

    def test_only_release_551_has_the_rows(self):
        for i in IDS:
            self.assertEqual([f['release'] for f in vp_own_fixes.OWN_FIXES if f['id'] == i], ['Release-5.5.1'], i)
        for i in ROW_IDS:
            self.assertEqual([r['release'] for r in self.table if r.get('own') == i], ['Release-5.5.1'], i)

    def test_fixed_files_are_the_tables_and_only_the_edits_differ(self):
        for i in ROW_IDS:
            fix = vp_own_fixes.by_id(i, 'Release-5.5.1')
            with self.subTest(fix=i):
                blob = git_show(fix['release'], fix['path'])
                fixed = vp_own_fixes.apply(fix, blob)
                row, = [r for r in self.table if r.get('own') == i]
                self.assertEqual(f"{row['mod']}/{row['path']}", fix['path'])
                self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(blob, 'release')).hexdigest(),
                                 row['sha_installed'])
                self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(fixed, 'fixed')).hexdigest(), row['sha_fixed'])
                self.assertEqual(len(vp_lua_fixes.installed(fixed, 'fixed')), row['size'])
                back = fixed.decode()
                for old, new in fix['edits']:
                    self.assertEqual(blob.decode().count(old), 1)
                    back = back.replace(new, old)
                self.assertEqual(back, blob.decode())

    def test_the_rows_go_where_the_installer_places_them(self):
        rows = {r['own']: r for r in self.table if r.get('own') in ROW_IDS}
        self.assertEqual(rows[ROW_IDS[0]]['mod'], '(3a) VP - EUI Compatibility Files')
        self.assertEqual(rows[ROW_IDS[0]]['ui'], 'CityView.lua')   # the modpack's UI copy too
        self.assertIn(rows['highlight-bonuses-options']['mod'], vp_own_fixes.GAME_FOLDERS)
        self.assertEqual(rows['highlight-bonuses-text']['mod'], vp_own_fixes.MYGAMES_TEXT)

    def test_the_lua_files_compile(self):
        comp = lupa51.LuaRuntime().eval('function(s, n) local f, e = loadstring(s, "=" .. n); return f ~= nil, e end')
        for i in ROW_IDS[:2]:
            fix = vp_own_fixes.by_id(i, 'Release-5.5.1')
            ok, err = comp(vp_own_fixes.apply(fix, git_show(fix['release'], fix['path'])).decode('utf-8'), i)
            self.assertTrue(ok, f'{i}: the fixed file does not compile under Lua 5.1: {err}')

    def test_the_text_file_parses_and_has_no_warning(self):
        fix = FIX['highlight-bonuses-text']
        fixed = vp_own_fixes.apply(fix, git_show(fix['release'], fix['path']))
        root = ET.fromstring(fixed)
        body, = [e.find('Text').text for e in root.iter('Replace')
                 if e.get('Tag') == 'TXT_KEY_EUI_HIGHLIGHT_BUILDING_BONUSES_BODY']
        self.assertEqual(body, "Highlight plots that would be buffed by a building when hovering over it in the city "
                               "view production menu.[NEWLINE][COLOR_NEGATIVE_TEXT](Requires reload to take effect.)"
                               "[ENDCOLOR]")
        self.assertNotIn('crash', body.lower())


if __name__ == '__main__':
    unittest.main()
