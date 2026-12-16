"""Ticket 5535: upstream #13840 (JohnsterID, merged 2026-12-12 as d092acf08) run under Lua 5.1 on the files the VP 5.5.1
installer ships: the Military Overview and the Squads list name every unit when a Great Prophet's owner has no religion
yet, where Release-5.5.1's files stop with a Lua error and leave the units after it out. Own code (GPL-3.0-or-later),
ticket 5535, 2026-12-12.

    python -X utf8 tools/installer/tests/test_vp_upstream_13840_lupa.py -v     (plain python: lupa is in the user site)

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa is a failure, not a skip (the form of the
five test_vp_own_fixes*.py lupa tests). The shipped files are made by build_installer.stage_vpfix from the committed table
and the Community-Patch-DLL clone (C5_VP_CLONE, read only; it must hold upstream's merge commits, installer-notes.md 31).

Each file's block of the religious and great person units in BuildUnitList (from "-- religious units" to the first
"-- Infixo: ShowXPinMO/end" after it, the lines #13840 changes) runs for a list of units as BuildUnitList's loop runs it:
each unit's row is named first, then the block adds the icon. Both whole files are also compiled.
"""
from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

import lupa.lua51 as lupa51  # no importorskip: a missing lupa is a failure

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
sys.path.insert(0, str(HERE))
import vp_lua_fixes  # noqa: E402
import build_installer  # noqa: E402
import test_vp_upstream_13840_13841 as t5535  # noqa: E402

KEYS = (t5535.MILOV, t5535.SQUADS)

# The game's side: unit types 1 Great Prophet, 2 Inquisitor, 3 Missionary, 4 Great General, 5 Warrior; religions 1 and
# 2 (no religion is -1, so GameInfo.Religions[-1] is nil as in the game)
MOCKS = r"""
GameInfo = {
  Units = { [1] = { ReligiousStrength = 1000, Type = "UNIT_PROPHET" }, [2] = { ReligiousStrength = 500, Type = "UNIT_INQUISITOR" },
            [3] = { ReligiousStrength = 1000, Type = "UNIT_MISSIONARY" }, [4] = { ReligiousStrength = 0, Type = "UNIT_GREAT_GENERAL" },
            [5] = { ReligiousStrength = 0, Type = "UNIT_WARRIOR" } },
  Religions = { [1] = { IconString = "[ICON_RELIGION_A]" }, [2] = { IconString = "[ICON_RELIGION_B]" } },
}
m_tGreatPeopleIcons = { UNIT_GREAT_GENERAL = "[ICON_GENERAL]" }
function new_unit(t, religion, spreads)
  return { GetUnitType = function() return t end, GetReligion = function() return religion end,
           GetSpreadsLeft = function() return spreads end,
           IsGreatPerson = function() return t == 1 or t == 4 end }
end
function new_instance()
  local i = { UnitName = {} }
  function i.UnitName:SetText(s) self.text = s end
  return i
end
"""


def block(text: str) -> str:
    start = text.index('\t\t-- religious units\n')
    end = text.index('-- Infixo: ShowXPinMO/end', start)
    return text[start:end]


def lua_for(text: str):
    """A Lua state with the mocks and `rows(units)`: BuildUnitList's loop over the units with the file's block; returns
    the names set so far and the error that stopped the loop (nil when none)."""
    lua = lupa51.LuaRuntime(unpack_returned_tuples=True)
    lua.execute(MOCKS)
    lua.execute(
        "function rows(units)\n"
        "  local names = {}\n"
        "  local ok, err = pcall(function()\n"
        "    for k, unit in ipairs(units) do\n"
        "      local unitname = 'unit' .. k\n"
        "      local instance = new_instance()\n"
        "      instance.UnitName:SetText( unitname )\n"
        + block(text) +
        "\n      names[k] = instance.UnitName.text\n"
        "    end\n"
        "  end)\n"
        "  return names, (not ok) and tostring(err) or nil\n"
        "end\n")
    return lua


class TestUnderLua(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = t5535.table()
        files = [f for f in t['file'] if f['release'] == t5535.REL and (f['mod'], f['path']) in KEYS]
        if len(files) != len(KEYS):
            raise AssertionError(f'{t5535.REL} rows for {KEYS}: {len(files)} found')
        dlls = sorted(d['sha256'] for d in t['dll'] if d['release'] == t5535.REL)
        with tempfile.TemporaryDirectory(prefix='t5535l-') as d:
            dst = Path(d) / 'vpfix'
            build_installer.stage_vpfix(dst, t5535.CLONE, t5535.REL, dlls, files)
            cls.shipped = {k: dst.joinpath(k[0], *k[1].split('/')).read_bytes().replace(b'\r\n', b'\n').decode('utf-8')
                           for k in KEYS}
        cls.release = {k: t5535.git_show(t5535.REL, '/'.join(k)).decode('utf-8') for k in KEYS}

    def run_rows(self, text, units_lua):
        lua = lua_for(text)
        names, err = lua.eval(f'(function() return rows({units_lua}) end)()')
        return [names[k] for k in sorted(names.keys())] if names else [], err

    PROPHET_FIRST = ('{ new_unit(5, -1, 0), new_unit(1, -1, 0), new_unit(2, 1, 0), new_unit(3, 2, 3), '
                     'new_unit(4, -1, 0) }')

    def test_the_release_files_stop_at_a_prophet_without_a_religion(self):
        """Failing first: Release-5.5.1's block raises for the prophet, and the units after it get no row."""
        for k in KEYS:
            names, err = self.run_rows(self.release[k], self.PROPHET_FIRST)
            self.assertIsNotNone(err, k)
            self.assertIn('attempt to index', err, k)
            self.assertEqual(names, ['unit1'], k)

    def test_the_shipped_files_name_every_unit(self):
        for k in KEYS:
            names, err = self.run_rows(self.shipped[k], self.PROPHET_FIRST)
            self.assertIsNone(err, k)
            self.assertEqual(names, ['unit1', 'unit2', 'unit3 [ICON_RELIGION_A]', 'unit4 [ICON_RELIGION_B]3',
                                     'unit5 [ICON_GENERAL]'], k)

    def test_with_a_religion_both_files_show_the_same(self):
        units = '{ new_unit(2, 1, 0), new_unit(3, 2, 2), new_unit(1, 1, 0), new_unit(1, 2, 1), new_unit(4, -1, 0) }'
        for k in KEYS:
            self.assertEqual(self.run_rows(self.shipped[k], units), self.run_rows(self.release[k], units), k)
            self.assertIsNone(self.run_rows(self.shipped[k], units)[1], k)

    def test_the_whole_shipped_files_compile(self):
        lua = lupa51.LuaRuntime(unpack_returned_tuples=True)
        load = lua.eval('function(s, n) local f, e = loadstring(s, n); return f ~= nil, e end')
        for k in KEYS:
            ok, err = load(self.shipped[k], k[1])
            self.assertTrue(ok, f'{k}: {err}')


if __name__ == '__main__':
    unittest.main()
