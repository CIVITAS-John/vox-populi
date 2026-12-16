"""Ticket 5575: upstream #13759 (vaderkos, trusted D358; open, taken at its head f30d8c82e) run under Lua 5.1 on the
files the VP 5.5.1 installer ships: MapmakerUtilities.lua's plot circles (now walked from cached ring offsets, with
Map.GetPlot wrapping the coordinates) and fertility sums (now with an optional per-scan table) give the same plots in the
same order and the same sums as Release-5.5.1's file, on stand-in maps with and without wrap, while asking the game far
less. Own code (GPL-3.0-or-later), ticket 5575, 2026-12-14 (it replaces the #13863 test of 2026-12-13).

    python -X utf8 tools/installer/tests/test_vp_upstream_13759_551_lupa.py -v     (plain python: lupa is in the user site)

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa is a failure, not a skip (the form of the
own-fix lupa tests). The shipped files are made by build_installer.stage_vpfix from the committed table and the
Community-Patch-DLL clone (C5_VP_CLONE, read only; it must hold refs/remotes/upstream/pr/13759 at f30d8c82e,
installer-notes.md 33).

Each whole MapmakerUtilities.lua (the release's, the shipped) is run in its own Lua state on the same stand-in map: a
grid of plots with terrain, feature, resource, yields and flags drawn from a fixed seed, the Map and plot methods the
file calls, each call counted. Map.GetPlot follows the DLL's CvMap::plot (coordRange: on a wrapping axis a negative
coordinate becomes range + (c % range) with C's truncating %, one at or past the range c % range; off the map nil), since
the shipped circles hand it unwrapped coordinates. Plot_GetPlotsInCircle and Plot_GetPlotCoordinatesInCircle are walked
for every plot of the map at several radius forms; Plot_GetFertilityInRange is summed for every plot at the ranges and
yields the placement uses. The equality is exact (the same additions in the same order).
"""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

import lupa.lua51 as lupa51  # no importorskip: a missing lupa is a failure

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
sys.path.insert(0, str(HERE))
import build_installer  # noqa: E402
import test_vp_upstream_13759_551 as t5575  # noqa: E402

# The game's side, as MapmakerUtilities.lua reads it. new_map(W, H, wrapX, wrapY, seed) makes the stand-in map; every
# Map and plot method counts one game call in `calls`.
MOCKS = r"""
include = function() end
CPK = { Table = { Copy = function(t) local r = {} for k, v in pairs(t) do r[k] = v end return r end } }
MapModData = { VP = {} }
TerrainTypes = { TERRAIN_GRASS = 0, TERRAIN_PLAINS = 1, TERRAIN_DESERT = 2, TERRAIN_TUNDRA = 3, TERRAIN_SNOW = 4,
                 TERRAIN_COAST = 5, TERRAIN_OCEAN = 6 }
FeatureTypes = { NO_FEATURE = -1, FEATURE_ICE = 0, FEATURE_JUNGLE = 1, FEATURE_MARSH = 2, FEATURE_OASIS = 3,
                 FEATURE_FLOOD_PLAINS = 4, FEATURE_FOREST = 5 }
YieldTypes = { YIELD_FOOD = 0, YIELD_PRODUCTION = 1, YIELD_GOLD = 2, YIELD_SCIENCE = 3, YIELD_CULTURE = 4, YIELD_FAITH = 5 }
PlotTypes = { PLOT_MOUNTAIN = 0, PLOT_HILLS = 1, PLOT_LAND = 2, PLOT_OCEAN = 3 }
GameInfo = { Resources = { [0] = { Happiness = 0, ResourceClassType = "RESOURCECLASS_RUSH" },
                           [1] = { Happiness = 0, ResourceClassType = "RESOURCECLASS_BONUS" },
                           [2] = { Happiness = 2, ResourceClassType = "RESOURCECLASS_LUXURY" },
                           [3] = { Happiness = 1, ResourceClassType = "RESOURCECLASS_LUXURY" } } }
calls = 0
local seed = 1
-- Park and Miller's generator: every product stays below 2^53, exact in Lua 5.1's doubles
local function rand(n) seed = (seed * 16807) % 2147483647; return math.floor(seed / 7) % n end
local P = {}
P.__index = P
function P:GetX() calls = calls + 1; return self.x end
function P:GetY() calls = calls + 1; return self.y end
function P:GetIndex() calls = calls + 1; return self.y * self.W + self.x end
function P:IsImpassable() calls = calls + 1; return self.plot == PlotTypes.PLOT_MOUNTAIN or self.feature == FeatureTypes.FEATURE_ICE end
function P:GetTerrainType() calls = calls + 1; return self.terrain end
function P:GetFeatureType() calls = calls + 1; return self.feature end
function P:GetResourceType() calls = calls + 1; return self.resource end
function P:GetNumResource() calls = calls + 1; return self.num end
function P:CalculateYield(y) calls = calls + 1; return self.yields[y] end
function P:IsFreshWater() calls = calls + 1; return self.fresh end
function P:GetPlotType() calls = calls + 1; return self.plot end
function P:IsLake() calls = calls + 1; return self.lake end
-- CvMap.h coordRange: C's % truncates (math.fmod in Lua 5.1)
local function range(c, n, wrap)
  if wrap then
    if c < 0 then return n + math.fmod(c, n) elseif c >= n then return math.fmod(c, n) end
  end
  return c
end
function new_map(W, H, wrapX, wrapY, s)
  seed = s
  local plots = {}
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      local p = setmetatable({ x = x, y = y, W = W, yields = {} }, P)
      p.plot = rand(10) == 0 and PlotTypes.PLOT_MOUNTAIN or (rand(4) == 0 and PlotTypes.PLOT_OCEAN or
               (rand(3) == 0 and PlotTypes.PLOT_HILLS or PlotTypes.PLOT_LAND))
      p.terrain = p.plot == PlotTypes.PLOT_OCEAN and (rand(2) == 0 and TerrainTypes.TERRAIN_OCEAN or TerrainTypes.TERRAIN_COAST)
                  or rand(5)
      p.feature = rand(3) == 0 and rand(6) or -1
      p.resource = rand(4) == 0 and rand(4) or -1
      p.num = rand(6)
      p.fresh = rand(3) == 0
      p.lake = p.terrain == TerrainTypes.TERRAIN_COAST and rand(4) == 0
      for i = 0, 5 do p.yields[i] = rand(4) end
      plots[y * W + x] = p
    end
  end
  Map = {
    GetGridSize = function() calls = calls + 1; return W, H end,
    IsWrapX = function() calls = calls + 1; return wrapX end,
    IsWrapY = function() calls = calls + 1; return wrapY end,
    GetPlot = function(x, y)
      calls = calls + 1
      x, y = range(x, W, wrapX), range(y, H, wrapY)
      if x < 0 or x >= W or y < 0 or y >= H then return nil end
      return plots[y * W + x]
    end,
  }
  return plots
end
-- the walk of every plot's circle, as one list of "x,y,r" strings (plots: the plot's coordinates)
function walk(W, H, minR, maxR, coords)
  local out = {}
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      local c = Map.GetPlot(x, y)
      if coords then
        for px, py, r in Plot_GetPlotCoordinatesInCircle(c, minR, maxR) do out[#out + 1] = px .. "," .. py .. "," .. r end
      else
        for p, r in Plot_GetPlotsInCircle(c, minR, maxR) do out[#out + 1] = p.x .. "," .. p.y .. "," .. r end
      end
      out[#out + 1] = "|"
    end
  end
  return table.concat(out, " ")
end
-- every plot's fertility in range, as one list of exact numbers (%.17g)
-- (t: the optional per-scan fertility table of #13759, passed as the fourth argument)
function sums(W, H, range, yieldID, t)
  local out = {}
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      out[#out + 1] = string.format("%.17g", Plot_GetFertilityInRange(Map.GetPlot(x, y), range, yieldID, t))
    end
  end
  return table.concat(out, " ")
end
function count(t) local n = 0 for _ in pairs(t) do n = n + 1 end return n end
"""

# (W, H, wrapX, wrapY): a small map whose rings wrap onto themselves, a map without wrap (rings cut at the edges), both
# wraps, and a Standard-like map (80 x 52, the size's grid) with the x wrap of most map scripts
MAPS = [(10, 8, True, False), (21, 13, False, False), (16, 10, True, True), (80, 52, True, False)]
# the radius forms: (r) = 1..r, (min, max) and a ring alone; 0 as the lower bound
RADII = [(3, None), (1, 2), (0, 3), (2, 2), (5, None)]
# (range, yield): the placement's ranges (the city state and natural wonder scans) and the yields it asks
RANGES = [(1, None), (2, None), (3, None), (2, 0), (3, 1)]


def lua_for(text: str):
    lua = lupa51.LuaRuntime(unpack_returned_tuples=True)
    lua.execute(MOCKS)
    lua.execute('new_map(4, 4, false, false, 1)')   # a Map for anything the file reads while it loads
    load = lua.eval('function(s, n) local f, e = loadstring(s, n); if not f then error(e) end; f() end')
    load(text, 'MapmakerUtilities.lua')
    return lua


class TestUnderLua(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = t5575.table()
        files = [f for f in t['file'] if f['release'] == t5575.REL and (f['mod'], f['path']) in t5575.KEYS]
        if len(files) != len(t5575.KEYS):
            raise AssertionError(f'{t5575.REL} rows for {t5575.KEYS}: {len(files)} found')
        dlls = sorted(d['sha256'] for d in t['dll'] if d['release'] == t5575.REL)
        with tempfile.TemporaryDirectory(prefix='t5575l-') as d:
            dst = Path(d) / 'vpfix'
            build_installer.stage_vpfix(dst, t5575.CLONE, t5575.REL, dlls, files)
            cls.shipped = {k: dst.joinpath(k[0], *k[1].split('/')).read_bytes().replace(b'\r\n', b'\n').decode('utf-8')
                           for k in t5575.KEYS}
        cls.release = {k: t5575.git_show(t5575.REL, '/'.join(k)).decode('utf-8') for k in t5575.KEYS}
        cls.rel = lua_for(cls.release[t5575.MMU])
        cls.fix = lua_for(cls.shipped[t5575.MMU])

    def same(self, got, want, what):
        """Long walk and sum strings compared without unittest's diff (quadratic on megabytes): the first
        differing item is named instead."""
        if got == want:
            return
        g, w = got.split(' '), want.split(' ')
        i = next((k for k, (a, b) in enumerate(zip(g, w)) if a != b), min(len(g), len(w)))
        self.fail(f'{what}: differs at item {i} of {len(w)}: {g[i:i + 3]} != {w[i:i + 3]}')

    def on_map(self, lua, m, seed=5575):
        lua.globals().new_map(*m, seed)
        lua.globals().calls = 0

    def test_the_release_has_no_table_argument(self):
        """Failing first: Release-5.5.1's Plot_GetFertilityInRange ignores a fourth argument and walks circles with a
        coroutine; the shipped one fills the table it is given."""
        self.assertIn('coroutine.wrap', self.release[t5575.MMU])
        self.assertNotIn('coroutine.wrap', self.shipped[t5575.MMU])
        m = MAPS[1]
        for lua, filled in ((self.rel, False), (self.fix, True)):
            self.on_map(lua, m)
            t = lua.table()
            lua.globals().sums(m[0], m[1], 2, None, t)
            self.assertEqual(lua.globals().count(t) == m[0] * m[1], filled)

    def test_the_circles_are_the_same_plots_in_the_same_order(self):
        for m in MAPS:
            for lo, hi in RADII:
                for coords in (False, True):
                    got = []
                    for lua in (self.rel, self.fix):
                        self.on_map(lua, m)
                        got.append(lua.globals().walk(m[0], m[1], lo, hi, coords))
                    self.same(got[1], got[0], (m, lo, hi, coords))
                    self.assertGreater(len(got[0]), m[0] * m[1] * 2, (m, lo, hi))   # not two empty walks

    def test_the_fertility_sums_are_equal_with_and_without_the_table(self):
        for m in MAPS:
            for rng, yld in RANGES:
                self.on_map(self.rel, m)
                want = self.rel.globals().sums(m[0], m[1], rng, yld)
                self.on_map(self.fix, m)
                plain = self.fix.globals().sums(m[0], m[1], rng, yld)
                t = self.fix.table()
                cached = self.fix.globals().sums(m[0], m[1], rng, yld, t)
                cached_again = self.fix.globals().sums(m[0], m[1], rng, yld, t)
                self.same(plain, want, (m, rng, yld))
                self.same(cached, want, (m, rng, yld, 'cached'))
                self.same(cached_again, want, (m, rng, yld, 'cached again'))
                # a varied stand-in map: many different sums, few plots without any fertility in range
                vals = want.split()
                self.assertGreater(len(set(vals)), min(50, len(vals) // 4), (m, rng, yld))
                self.assertLess(vals.count('0'), len(vals) // 4, (m, rng, yld))

    def test_the_plot_index_with_the_width_passed(self):
        """GetLuaPlotIndexFromCoordinates(x, y, iMapW), as the shipped AssignStartingPlots.lua calls it, is the same
        index as without the width."""
        m = MAPS[3]
        self.on_map(self.fix, m)
        got = self.fix.eval(f'(function() local o = {{}} for y = 0, {m[1] - 1} do for x = 0, {m[0] - 1} do '
                            f'o[#o + 1] = GetLuaPlotIndexFromCoordinates(x, y, {m[0]}) .. "" end end '
                            f'return table.concat(o, " ") end)()')
        self.on_map(self.rel, m)
        want = self.rel.eval(f'(function() local o = {{}} for y = 0, {m[1] - 1} do for x = 0, {m[0] - 1} do '
                             f'o[#o + 1] = GetLuaPlotIndexFromCoordinates(x, y) .. "" end end '
                             f'return table.concat(o, " ") end)()')
        self.same(got, want, 'plot index')

    def test_far_fewer_game_calls(self):
        """The Standard-like map, every plot's fertility at range 3 (a natural wonder scan): the shipped file asks the
        game less than the release's file without the table (no coroutine, no ApplyHexAdjustment's map reads), and far
        less with one table for the scan."""
        m = MAPS[3]
        self.on_map(self.rel, m)
        self.rel.globals().sums(m[0], m[1], 3, None)
        rel_calls = self.rel.globals().calls
        self.on_map(self.fix, m)
        self.fix.globals().sums(m[0], m[1], 3, None)
        plain_calls = self.fix.globals().calls
        self.on_map(self.fix, m)
        self.fix.globals().sums(m[0], m[1], 3, None, self.fix.table())
        cached_calls = self.fix.globals().calls
        print(f'\ngame calls, 80 x 52, every plot at range 3: release {rel_calls}, shipped {plain_calls}, '
              f'shipped with the table {cached_calls}')
        self.assertLess(plain_calls, rel_calls)
        self.assertLess(cached_calls * 5, rel_calls)

    def test_a_dropped_entry_is_scored_again(self):
        """The table keeps a plot's score until the caller drops it (the shipped AssignStartingPlots.lua drops each plot
        a city state placement clears of ice, and opens a new table per scan); without the drop the old score stays."""
        m = MAPS[1]
        for lua in (self.rel, self.fix):
            self.on_map(lua, m)
        p = '(Map.GetPlot(10, 6))'
        before = self.rel.eval(f'Plot_GetFertilityInRange({p}, 2)')
        self.fix.execute('T5575 = {}')
        self.assertEqual(self.fix.eval(f'Plot_GetFertilityInRange({p}, 2, nil, T5575)'), before)
        change = 'local q = Map.GetPlot(11, 6); q.yields[0] = q.yields[0] + 7; q.plot = PlotTypes.PLOT_LAND; ' \
                 'q.terrain = TerrainTypes.TERRAIN_GRASS; q.feature = -1'
        self.fix.execute(change)
        self.rel.execute(change)
        after = self.rel.eval(f'Plot_GetFertilityInRange({p}, 2)')
        self.assertNotEqual(after, before)
        self.assertEqual(self.fix.eval(f'Plot_GetFertilityInRange({p}, 2, nil, T5575)'), before)   # remembered
        self.fix.execute('T5575[Map.GetPlot(11, 6):GetIndex()] = nil')
        self.assertEqual(self.fix.eval(f'Plot_GetFertilityInRange({p}, 2, nil, T5575)'), after)
        self.assertEqual(self.fix.eval(f'Plot_GetFertilityInRange({p}, 2)'), after)

    def test_the_whole_shipped_files_compile(self):
        lua = lupa51.LuaRuntime(unpack_returned_tuples=True)
        load = lua.eval('function(s, n) local f, e = loadstring(s, n); return f ~= nil, e end')
        for k in t5575.KEYS:
            ok, err = load(self.shipped[k], k[1])
            self.assertTrue(ok, f'{k}: {err}')


if __name__ == '__main__':
    unittest.main()
