"""Ticket 6022: the Courthouse can be sold, and hidden from the production list, in EUI's city screen: upstream pull
request #13932 by JohnsterID, taken over Release-5.5.1's CityView.lua beside the patch's own Highlight Building Bonuses
(tools/installer/vp_own_fixes.py, 'eui-courthouse', in the row of 'highlight-bonuses-cityview'). Own code
(GPL-3.0-or-later), impl-6022, 2026-12-23.

    C5_VP_CLONE=<clone> python -X utf8 tools/installer/tests/test_vp_own_fixes_courthouse.py -v

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa, clone or tag is a failure, not a skip.

The whole CityView.lua (the release's, the one 0.1b9h3 lays, and the one the committed table ships now) is loaded under
Lua 5.1 on stand-ins for the game, and its own callbacks are pressed: the sell button of a building, Yes and No, the
mouse on a row of the production list, the H key. Building 0 is the Courthouse, as in Vox Populi's database.
The install side is test_vpfix_courthouse.py.
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import unittest
from pathlib import Path

import lupa.lua51 as lupa51  # no importorskip: a missing lupa is a failure

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_own_fixes  # noqa: E402
import vp_lua_fixes  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (HERE / 'C5_VP_CLONE-not-set'))   # 5625: no default
RELEASE = 'Release-5.5.1'
PATH = '(3a) VP - EUI Compatibility Files/LUA/CityView.lua'
HIGHLIGHT, OURS = 'highlight-bonuses-cityview', 'eui-courthouse'
# CityView.lua as the repository holds it (LF) at upstream #13932's head 9b440e8fc3; its base's file is Release-5.5.1's
PR_HEAD_SHA = 'f05bec290fa7df4f689982804f25c9b2ff71f2633049715a2416b828147ac85d'
H3_SHA = '05faef126503b591fc11c6cda8810cff78d4e0ca14372429ad52517612ab823f'   # the file 0.1b9h3 lays (installed form)


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


ROWS = [r for r in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
        if r['release'] == RELEASE and f"{r['mod']}/{r['path']}" == PATH]
BLOB = git_show(RELEASE, PATH)
STOCK = BLOB.decode('utf-8')
H3 = vp_own_fixes.apply(vp_own_fixes.by_id(HIGHLIGHT, RELEASE), BLOB).decode('utf-8')
SHIPPED = vp_own_fixes.apply(vp_own_fixes.by_id(ROWS[0]['own'], RELEASE), BLOB).decode('utf-8')

COURTHOUSE, GARDEN, LAST = 0, 7, 254

# Anything the file asks for and the test does not name is an object that answers everything; controls keep what is set.
GAME = r"""
local ANY = {}
local function any() return setmetatable({}, ANY) end
ANY.__index = function(t, k)
  if type(k) == "number" then return nil end
  local v = any(); rawset(t, k, v); return v
end
ANY.__call = any
ANY.__concat = function() return "x" end
ANY.__lt = function() return false end
ANY.__le = function() return false end
for _, op in ipairs{ "__add", "__sub", "__mul", "__div", "__unm", "__mod" } do ANY[op] = function() return 1 end end
setmetatable(_G, { __index = function(t, k)
  if k == "InStrategicView" then return nil end
  local v = any(); rawset(t, k, v); return v
end })
local function nothing() end
print = nothing

local METHODS = {
  SetHide = function(self, b) self.hidden = b end,
  IsHidden = function(self) return self.hidden == true end,
  SetText = function(self, s) self.text = tostring(s) end,
  SetVoid1 = function(self, v) self.v1 = v end,
  SetVoids = function(self, a, b) self.v1, self.v2 = a, b end,
  GetVoid1 = function(self) return self.v1 end,
  GetVoid2 = function(self) return self.v2 end,
  RegisterCallback = function(self, event, f) self.cb = self.cb or {}; self.cb[event] = f end,
}
for _, k in ipairs{ "GetSizeX", "GetSizeY", "GetOffsetX", "GetOffsetY" } do METHODS[k] = function() return 100 end end
local CONTROL = { __index = function(_, k) return METHODS[k] or (type(k) == "string" and k:match("^%u") and nothing) or nil end }
Controls = setmetatable({}, { __index = function(t, k)
  local c = setmetatable({ hidden = (k == "SellBuildingConfirm") }, CONTROL); rawset(t, k, c); return c
end })
ContextPtr = setmetatable({ SetInputHandler = function(_, f) input = f end }, { __index = function() return nothing end })

Keys = { VK_ESCAPE = 27, VK_RETURN = 13, VK_LEFT = 37, VK_RIGHT = 39, H = 72 }
KeyEvents = { KeyDown = 1, KeyUp = 2 }
Mouse = { eLClick = 1, eRClick = 2, eMouseEnter = 3, eMouseExit = 4 }
OrderTypes = { ORDER_TRAIN = 0, ORDER_CONSTRUCT = 1, ORDER_CREATE = 2, ORDER_MAINTAIN = 3 }
AdvisorTypes = { ADVISOR_ECONOMIC = 0, ADVISOR_MILITARY = 1, ADVISOR_SCIENCE = 2, ADVISOR_FOREIGN = 3 }
UIManager = { GetScreenSizeVal = function() return 1920, 1080 end }

log = {}
local function note(...) log[#log + 1] = table.concat({ ... }, " ") end
city = { sellable = {}, hidden = {}, puppet = false }
local CITY = {
  GetID = function() return 4242 end, GetOwner = function() return 0 end,
  IsPuppet = function() return city.puppet end,
  IsBuildingSellable = function(_, b) return city.sellable[b] == true end,
  GetSellBuildingRefund = function() return 40 end,
  SetBuildingHidden = function(_, b) note("hide", b) end,
  GetPlotsBoostedByBuilding = function(_, b) note("boosted", b) end,
}
local CITY_OBJ = setmetatable({}, { __index = CITY })
selected = nil
UI = setmetatable({ GetHeadSelectedCity = function() return selected end }, { __index = function() return nothing end })
Network = setmetatable({
  SendSellBuilding = function(c, b) note("sell", c, b) end,
  SendUpdateCityCitizens = function(c) note("citizens", c) end }, { __index = function() return nothing end })
Game = setmetatable({ GetActivePlayer = function() return 0 end, IsNetworkMultiPlayer = function() return false end,
                      GetReligionName = nothing, GetActiveLeague = nothing, GetNumYieldTypes = function() return 0 end },
                    { __index = function() return nothing end })
Players = { [0] = any() }
local handlers = {}
Events = setmetatable({}, { __index = function(t, name)
  local list = {}; handlers[name] = list
  local e = setmetatable({ Add = function(f) list[#list + 1] = f end }, { __call = nothing })
  rawset(t, name, e); return e
end })
store = {}
Modding = { OpenUserData = function()
  return { GetValue = function(n) return store[n] end, SetValue = function(n, v) store[n] = v end } end,
  GetActivatedModEntryPoints = function() return function() end end }
local function instances() return setmetatable({}, { __index = function() return nothing end }) end
StackInstanceManager = instances
local BUILDINGS = setmetatable({}, { __index = function(_, b) return { ID = b, Description = "B" .. b } end })
EUI = any()
EUI.table = setmetatable({}, { __call = function(_, ...) return { ... } end, __index = table })
EUI.GameInfoCache = setmetatable({ Buildings = BUILDINGS,
  Specialists = setmetatable({}, { __call = function() return function() end end, __index = function() return nil end }) },
  { __index = function() return any() end })
-- an upvalue of the file by name, searched from its registered handlers: the one the file's own functions share
local function search(name, act)
  local seen, todo = {}, {}
  local function push(v)
    if (type(v) == "function" or type(v) == "table") and not seen[v] and v ~= _G then seen[v] = true; todo[#todo + 1] = v end
  end
  push(input); for _, l in pairs(handlers) do for _, f in ipairs(l) do push(f) end end
  for _, c in pairs(Controls) do for _, f in pairs(rawget(c, "cb") or {}) do push(f) end end
  while #todo > 0 do
    local f = table.remove(todo)
    if type(f) == "function" then
      if debug.getinfo(f, "S").what ~= "C" then
        local i = 1
        while true do
          local n, v = debug.getupvalue(f, i)
          if not n then break end
          if n == name then return act(f, i, v) end
          push(v); i = i + 1
        end
      end
    else for _, v in next, f do push(v) end end
  end
  error("the file has no upvalue " .. name)
end
function get(name) return search(name, function(_, _, v) return v end) end
function set(name, value) return search(name, function(f, i) debug.setupvalue(f, i, value) end) end

function load_file(src)
  local f, e = loadstring(src, "=CityView.lua")
  if not f then error(e) end
  f()
  for _, g in ipairs({ unpack(handlers.SequenceGameInitComplete) }) do g() end
  set("UpdateCityView", function() note("update") end)      -- the redraw is not what is tested
  set("g_isViewingMode", false)
  selected = CITY_OBJ
end
function sell(b) get("SellBuilding")(b) end                 -- the click on a building's sell button
function press(name) local c = Controls[name]; c.cb[Mouse.eLClick](c.v1, c.v2, c) end
function enter(b, order) get("g_SelectionListCallBacks").Button[Mouse.eMouseEnter](order or 1, b) end
function leave(b) get("g_SelectionListCallBacks").Button[Mouse.eMouseExit](1, b) end
function key(k) return input(KeyEvents.KeyDown, k) end
function taken() local s = table.concat(log, ", "); log = {}; return s end
"""


class City:
    """One loaded CityView.lua with a selected city of the player."""

    def __init__(self, src, stored=None):
        self.rt = lupa51.LuaRuntime()
        self.g = self.rt.globals()
        self.rt.execute(GAME)
        for k, v in (stored or {}).items():
            self.g.store[k] = v
        self.g.load_file(src)
        for b in (COURTHOUSE, GARDEN, LAST):
            self.g.city.sellable[b] = True
        self.g.taken()

    def sell(self, b, then='YesButton'):
        self.g.sell(b)
        opened = not self.g.Controls.SellBuildingConfirm.hidden
        if then:
            self.g.press(then)
        return opened, self.g.taken()

    def hide(self, b):
        self.g.enter(b)
        self.g.taken()
        self.g.key(self.g.Keys.H)
        return self.g.taken()


def sold(b):
    return True, f'sell 4242 {b}, citizens 4242'


class TestSell(unittest.TestCase):
    def test_the_courthouse_is_sold(self):
        self.assertEqual(City(SHIPPED).sell(COURTHOUSE), sold(COURTHOUSE))

    def test_the_fault_in_the_release_and_in_0_1b9h3(self):
        for src in (STOCK, H3):
            self.assertEqual(City(src).sell(COURTHOUSE), (True, ''), 'the confirmation opens, Yes sells nothing')

    def test_other_buildings_as_before(self):
        for src in (STOCK, SHIPPED):
            for b in (GARDEN, LAST):
                self.assertEqual(City(src).sell(b), sold(b))

    def test_no_and_escape_and_a_second_yes_sell_nothing(self):
        for b in (COURTHOUSE, GARDEN):
            c = City(SHIPPED)
            self.assertEqual(c.sell(b, 'NoButton'), (True, ''))
            c.g.press('YesButton')               # the voids are -1, -1 now
            self.assertEqual(c.g.taken(), '')
            c.sell(b, None)
            c.g.key(c.g.Keys.VK_ESCAPE)
            c.g.press('YesButton')
            self.assertEqual(c.g.taken(), '')
            self.assertEqual(c.sell(b), sold(b))
            c.g.press('YesButton')               # sold once
            self.assertEqual(c.g.taken(), '')

    def test_not_sellable_opens_nothing(self):
        c = City(SHIPPED)
        c.g.city.sellable[COURTHOUSE] = False
        self.assertEqual(c.sell(COURTHOUSE), (False, ''))


class TestHide(unittest.TestCase):
    def test_h_hides_the_courthouse(self):
        self.assertEqual(City(SHIPPED).hide(COURTHOUSE), f'hide {COURTHOUSE}, update')

    def test_the_fault_in_the_release_and_in_0_1b9h3(self):
        for src in (STOCK, H3):
            self.assertEqual(City(src).hide(COURTHOUSE), '')

    def test_other_buildings_as_before(self):
        for src in (STOCK, SHIPPED):
            self.assertEqual(City(src).hide(GARDEN), f'hide {GARDEN}, update')

    def test_h_without_a_building_under_the_mouse_does_nothing(self):
        c = City(SHIPPED)
        c.g.key(c.g.Keys.H)                      # never on a row
        self.assertEqual(c.g.taken(), '')
        c.g.enter(COURTHOUSE)
        c.g.leave(COURTHOUSE)                    # off the row again
        c.g.taken()
        c.g.key(c.g.Keys.H)
        self.assertEqual(c.g.taken(), '')
        c.g.enter(COURTHOUSE, 0)                 # unit 0 of the list, not a building
        c.g.key(c.g.Keys.H)
        self.assertEqual(c.g.taken(), '')

    def test_a_puppet_hides_nothing(self):
        c = City(SHIPPED)
        c.g.city.puppet = True
        self.assertEqual(c.hide(COURTHOUSE), '')


class TestHighlight(unittest.TestCase):
    """D411: Highlight Building Bonuses goes on working in the joined file."""

    def boosted(self, src, stored, b):
        c = City(src, stored)
        c.g.enter(b)
        return c.g.taken()

    def test_on_by_default_and_off_when_turned_off(self):
        for b in (COURTHOUSE, GARDEN):
            for src in (H3, SHIPPED):
                self.assertEqual(self.boosted(src, {}, b), f'boosted {b}')
                self.assertEqual(self.boosted(src, {'HighlightBuildingBonuses': 0,
                                                    'VP64HighlightBuildingBonusesOnce': 1}, b), '')
            self.assertEqual(self.boosted(STOCK, {}, b), '')


class TestFile(unittest.TestCase):
    def test_one_row_for_the_file_with_both_changes(self):
        self.assertEqual([r['own'] for r in ROWS], [HIGHLIGHT + '+' + OURS])
        self.assertEqual(ROWS[0]['ui'], 'CityView.lua')      # the modpack's own UI copy too
        blob, fixed = (vp_lua_fixes.installed(b, 'x') for b in (BLOB, SHIPPED.encode()))
        self.assertEqual(hashlib.sha256(blob).hexdigest(), ROWS[0]['sha_installed'])
        self.assertEqual((hashlib.sha256(fixed).hexdigest(), len(fixed)), (ROWS[0]['sha_fixed'], ROWS[0]['size']))
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(H3.encode(), 'x')).hexdigest(), H3_SHA)

    def test_the_edits_are_the_pull_requests(self):
        fix = vp_own_fixes.by_id(OURS, RELEASE)
        self.assertEqual(hashlib.sha256(vp_own_fixes.apply(fix, BLOB)).hexdigest(), PR_HEAD_SHA)
        self.assertEqual(fix['author'], 'JohnsterID')
        self.assertIn('#13932 by JohnsterID', fix['what'])   # the notice prints this
        self.assertIn('#13932 by JohnsterID', vp_own_fixes.by_id(ROWS[0]['own'], RELEASE)['what'])

    def test_only_release_551_has_it(self):
        self.assertEqual([f['release'] for f in vp_own_fixes.OWN_FIXES if f['id'] == OURS], [RELEASE])

    def test_any_other_text_is_refused(self):
        for old, _new in vp_own_fixes.by_id(OURS, RELEASE)['edits']:
            for text in (STOCK.replace(old, ''), STOCK + old):
                with self.assertRaises(vp_own_fixes.EditRefused):
                    vp_own_fixes.apply(vp_own_fixes.by_id(ROWS[0]['own'], RELEASE), text.encode())


if __name__ == '__main__':
    unittest.main()
