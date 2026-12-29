"""Ticket 5644 (epic 5628 C12, D420, row P2): the own fixes 'eui-unitflags-byid' and 'eui-plothelp-improvement'
(tools/installer/vp_own_fixes.py; the code is OberjarlMagnus's, taken over unchanged) on Release-5.5.1's EUI
compatibility files. Own code (GPL-3.0-or-later), impl-5644, 2026-12-16.

    C5_VP_CLONE=<clone> python -X utf8 tools/installer/tests/test_vp_own_fixes_unitflags_byid.py -v

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa is a failure, not a skip. The release's
files are read from the Community-Patch-DLL clone (C5_VP_CLONE, no default since ticket 5625), read
only; a missing clone or tag is a failure too.

The whole UnitFlagManager.lua (the release's and the fixed one) runs under Lua 5.1 on stand-ins for the game: a small
map with a city, two players, units of four kinds (military, civilian, aircraft, carrier) and the events the game sends
(created, moved, loaded on a carrier and off, embarked, fortified, garrisoned, selected, damaged, destroyed). Every
call on an interface control is recorded. A unit the game has deleted answers every method with "Invalid instance!"
(the DLL's error for an invalidated instance on VP 5.5.1; in the 32-bit game the call reads the freed unit).
- With every unit alive, both files make the same control calls, event by event (TestSameFlags).
- When an event still arrives for a unit the game has deleted (before SerialEventUnitDestroyed removes its flag), the
  release's file calls the deleted unit and stops with a Lua error; the fixed file calls no deleted unit and draws
  nothing for it (TestUnitAlreadyGone). The release's failures are the bug, shown first.
"""
from __future__ import annotations

import os
import random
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

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625: no default
FIX_ID = 'eui-unitflags-byid'
PLOTHELP_ID = 'eui-plothelp-improvement'
FIX = vp_own_fixes.by_id(FIX_ID, 'Release-5.5.1')
PLOTHELP = vp_own_fixes.by_id(PLOTHELP_ID, 'Release-5.5.1')


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


BLOB = git_show(FIX['release'], FIX['path'])
RELEASE = BLOB.decode('utf-8')
FIXED = vp_own_fixes.apply(FIX, BLOB).decode('utf-8')

W, H, CITY = 4, 3, 5          # the map: 4 x 3 plots, a city on plot 5 (x 1, y 1)

# The game's side.
MOCKS = r"""
trace, errs, deadcalls, lookups, unitcalls, moving = {}, {}, 0, 0, 0, false
local W, H = %(W)d, %(H)d
local function fmt(v)
  local t = type(v)
  if t == "number" then return string.format("%%.4g", v) end
  if t == "table" then return tostring(rawget(v, "_name") or "table") end
  if t == "function" then return "function" end
  return tostring(v)
end
local function rec(s) trace[#trace + 1] = s end

-- interface controls: every method call is recorded (Get/Is answers for the two the file reads back)
local CTLM = {}
local function newctl(name) return setmetatable({ _name = name }, CTLM) end
CTLM.__index = function(c, k)
  if type(k) ~= "string" or not k:match("^%%u") then return nil end
  return function(self, ...)
    local n, a = select("#", ...), { ... }
    for i = 1, n do a[i] = fmt(a[i]) end
    rec(rawget(self, "_name") .. ":" .. k .. "(" .. table.concat(a, ",", 1, n) .. ")")
    if k == "GetOffsetVal" then return 0, 0 end
    if k == "IsHidden" then return false end
  end
end
local ninst = 0
local INSTM = { __index = function(t, k)
  if type(k) == "string" and k:match("^%%u") then
    local c = newctl(rawget(t, "_name") .. "." .. k)
    rawset(t, k, c)
    return c
  end
end }
Controls = setmetatable({}, { __index = function(t, k) local c = newctl(k); rawset(t, k, c); return c end })
ContextPtr = newctl("ContextPtr")
rawset(ContextPtr, "BuildInstanceForControl", function(self, kind, t, parent)
  ninst = ninst + 1
  rawset(t, "_name", kind .. ninst)
  setmetatable(t, INSTM)
  rec("build " .. kind .. ninst .. " in " .. fmt(parent))
end)
rawset(ContextPtr, "LookUpControl", function() return nil end)
rawset(ContextPtr, "IsHotLoad", function() return false end)

-- events: each handler under pcall, as the game runs them (an error is logged, the next handler still runs)
local function events(prefix)
  return setmetatable({}, { __index = function(t, name)
    local e = { handlers = {} }
    e.Add = function(f) table.insert(e.handlers, f) end
    e.Remove = function() end
    setmetatable(e, { __call = function(_, ...)
      for _, f in ipairs(e.handlers) do
        local ok, err = pcall(f, ...)
        if not ok then errs[#errs + 1] = prefix .. name .. ": " .. tostring(err) end
      end
    end })
    rawset(t, name, e)
    return e
  end })
end
Events, LuaEvents = events(""), events("LuaEvents.")

-- units: a deleted unit answers every method with the DLL's error
units = { [0] = {}, [1] = {} }
local UM = {}
local UMT = {}
UMT.__index = function(u, k)
  if rawget(u, "deleted") then
    return function() deadcalls = deadcalls + 1; error("Invalid instance!", 2) end
  end
  unitcalls = unitcalls + 1                      -- a method looked up is a method called (the game call count)
  local m = UM[k]
  if m then return m end
  if type(k) == "string" then
    if k:match("^Is") or k:match("^Has") or k:match("^Can") then return function() return false end end
    if k:match("^Get") then return function() return 0 end end
  end
end
function UM.GetID(u) return rawget(u, "id") end
function UM.GetOwner(u) return rawget(u, "owner") end
function UM.GetPlot(u) return rawget(u, "plot") end
function UM.GetX(u) return rawget(u, "plot").x end
function UM.GetY(u) return rawget(u, "plot").y end
function UM.GetTransportUnit(u) return rawget(u, "transport") end
function UM.IsCargo(u) return rawget(u, "transport") ~= nil end
function UM.GetCargo(u)
  local n = 0
  for _, v in pairs(units[rawget(u, "owner")]) do if rawget(v, "transport") == u then n = n + 1 end end
  return n
end
function UM.HasCargo(u) return UM.GetCargo(u) > 0 end
function UM.IsEmbarked(u) return rawget(u, "embarked") end
function UM.IsGarrisoned(u) return rawget(u, "garrisoned") end
function UM.GetFortifyTurns(u) return rawget(u, "fortify") end
function UM.IsCombatUnit(u) return rawget(u, "kind") == "mil" end
function UM.GetDomainType(u) return rawget(u, "kind") == "air" and 1 or 0 end
function UM.GetMaxHitPoints() return 100 end
function UM.GetDamage(u) return rawget(u, "damage") end
function UM.CanMove() return true end
function UM.GetSquadNumber() return -1 end

local function fallback(t, k)
  if type(k) == "string" then
    if k:match("^Is") or k:match("^Has") or k:match("^Can") then return function() return false end end
    if k:match("^Get") then return function() return 0 end end
  end
end
Players, Teams = {}, {}
for i = 0, 1 do
  Players[i] = setmetatable({
    GetUnitByID = function(_, id) lookups = lookups + 1; return units[i][id] end,
    GetTeam = function() return i end,
    IsAlive = function() return true end,
  }, { __index = fallback })
  Teams[i] = setmetatable({ IsAtWar = function() return false end }, { __index = fallback })
end

-- the map
local PLM = {}
PLM.__index = PLM
function PLM:GetX() return self.x end
function PLM:GetY() return self.y end
function PLM:GetPlotIndex() return self.y * W + self.x end
function PLM:GetPlotCity() return self.city end
function PLM:IsCity() return self.city ~= nil end
function PLM:GetNumUnits() return #self.units end
function PLM:GetUnit(i) return self.units[i + 1] end
function PLM:IsVisible() return true end
function PLM:GetAirUnitsTooltip() return "air units" end
plots = {}
for y = 0, H - 1 do for x = 0, W - 1 do plots[y * W + x] = setmetatable({ x = x, y = y, units = {} }, PLM) end end
plots[%(CITY)d].city = { GetTeam = function() return 0 end }
Map = { GetPlot = function(x, y) return plots[y * W + x] end, GetPlotByIndex = function(i) return plots[i] end }

DomainTypes = { DOMAIN_LAND = 0, DOMAIN_AIR = 1, DOMAIN_SEA = 2 }
Game = setmetatable({ GetActivePlayer = function() return 0 end, GetActiveTeam = function() return 0 end,
                      IsCustomModOption = function() return false end }, { __index = fallback })
function GridToWorld(x, y) return x * 100, y * 100, 0 end
function ToGridFromHex(x, y) return x, y end
function InStrategicView() return false end
function UnitMoving() return moving end
Locale = setmetatable({}, { __index = function() return function(s) return s end end })
Mouse = { eLClick = 1, eRClick = 2, eMouseEnter = 3, eMouseExit = 4 }
PreGame, ReligionTypes, GameInfoTypes = {}, {}, {}
UI = { GetUnitFlagIcon = function() return 0, "FLAGATLAS" end, GetUnitPortraitIcon = function() return 0, "ATLAS" end }
Modding = { OpenUserData = function() return { GetValue = function() return 0 end, SetValue = function() end } end }
TTManager = { GetTypeControlTable = function() end }
function include() end
function print() end
local function colors(prefix) return setmetatable({}, { __index = function(_, k) return prefix .. tostring(k) end }) end
EUI = { IconLookup = function(offset, size, atlas) return offset, atlas end, IconHookup = function() return true end,
        CivIconHookup = function() return true end,
        Color = function(r, g, b, a) return string.format("rgba(%%g,%%g,%%g,%%g)", r, g, b, a) end,
        GameInfoCache = setmetatable({}, { __index = function() return {} end }),
        PrimaryColors = colors("primary"), BackgroundColors = colors("background"),
        ShortUnitTip = function() return "" end }

function load_file(src)
  local f, e = loadstring(src, "=UnitFlagManager.lua")
  if not f then error(e) end
  f()
end

-- the world's changes, each with the events the game sends for it
local nextid = 100
local function unplace(u)
  local list = rawget(u, "plot").units
  for i = #list, 1, -1 do if list[i] == u then table.remove(list, i) end end
end
local function place(u, p)
  rawset(u, "plot", p)
  table.insert(p.units, u)
end
local function pos(u)
  local p = rawget(u, "plot")
  return { x = p.x * 100, y = p.y * 100, z = 0 }
end
function create(owner, kind, pi)
  local u = setmetatable({ id = nextid, owner = owner, kind = kind, embarked = false, garrisoned = false, fortify = 0,
                           damage = 0 }, UMT)
  nextid = nextid + 1
  units[owner][u.id] = u
  place(u, plots[pi])
  Events.SerialEventUnitCreated(owner, u.id, { x = plots[pi].x, y = plots[pi].y }, 0, 0, 0, 0, 0, 0, 2, false,
                                kind == "mil", true)
  return u.id
end
local function cargo_of(u)
  local c = {}
  for _, v in pairs(units[rawget(u, "owner")]) do if rawget(v, "transport") == u then c[#c + 1] = v end end
  table.sort(c, function(a, b) return rawget(a, "id") < rawget(b, "id") end)
  return c
end
function move(owner, id, pi)
  local u = units[owner][id]
  moving = true
  unplace(u); place(u, plots[pi])
  for _, c in ipairs(cargo_of(u)) do unplace(c); place(c, plots[pi]) end
  Events.LocalMachineUnitPositionChanged(owner, id, pos(u))
  moving = false
  Events.LocalMachineUnitPositionChanged(owner, id, pos(u))
  Events.UnitMoveQueueChanged(owner, id, false)
  for _, c in ipairs(cargo_of(u)) do Events.UnitMoveQueueChanged(owner, rawget(c, "id"), false) end
end
function load(owner, id, carrier)
  local u, c = units[owner][id], units[owner][carrier]
  rawset(u, "transport", c)
  unplace(u); place(u, rawget(c, "plot"))
  Events.UnitMoveQueueChanged(owner, id, false)
end
function unload(owner, id)
  rawset(units[owner][id], "transport", nil)
  Events.UnitMoveQueueChanged(owner, id, false)
end
function embark(owner, id)
  local u = units[owner][id]
  rawset(u, "embarked", not rawget(u, "embarked"))
  Events.UnitEmbark(owner, id)
end
function fortify(owner, id, n)
  rawset(units[owner][id], "fortify", n)
  Events.UnitActionChanged(owner, id)
end
function garrison(owner, id, b)
  rawset(units[owner][id], "garrisoned", b)
  Events.UnitGarrison(owner, id, b)
end
function select_unit(owner, id, b) Events.UnitSelectionChanged(owner, id, 0, 0, 0, b) end
function damage(owner, id, d)
  rawset(units[owner][id], "damage", d)
  Events.SerialEventUnitSetDamage(owner, id, d)
end
local function delete(u)
  units[rawget(u, "owner")][rawget(u, "id")] = nil
  unplace(u)
  rawset(u, "deleted", true)
end
-- a unit deleted by the game (killed, a settler founding a city, ...); `late` names the events that still arrive for it
-- before SerialEventUnitDestroyed (its cargo is deleted with it)
function kill(owner, id, late)
  local u = units[owner][id]
  local where = pos(u)
  local cargo = cargo_of(u)
  for _, c in ipairs(cargo) do delete(c) end
  delete(u)
  for _, e in ipairs(late or {}) do
    if e == "move" then Events.UnitMoveQueueChanged(owner, id, false)
    elseif e == "action" then Events.UnitActionChanged(owner, id)
    elseif e == "embark" then Events.UnitEmbark(owner, id)
    elseif e == "position" then moving = true; Events.LocalMachineUnitPositionChanged(owner, id, where); moving = false
    elseif e == "teleport" then Events.SerialEventUnitTeleportedToHex(0, 0, owner, id)
    end
  end
  for _, c in ipairs(cargo) do Events.SerialEventUnitDestroyed(owner, rawget(c, "id")) end
  Events.SerialEventUnitDestroyed(owner, id)
end
-- a carrier upgraded: the game makes the new unit, moves the cargo onto it and deletes the old carrier; the cargo's
-- move events can come before or after the old carrier's SerialEventUnitDestroyed
function upgrade(owner, id, cargo_first)
  local old = units[owner][id]
  local new = create(owner, "carrier", rawget(old, "plot"):GetPlotIndex())
  local cargo = cargo_of(old)
  for _, c in ipairs(cargo) do rawset(c, "transport", units[owner][new]) end
  delete(old)
  if not cargo_first then Events.SerialEventUnitDestroyed(owner, id) end
  for _, c in ipairs(cargo) do Events.UnitMoveQueueChanged(owner, rawget(c, "id"), false) end
  if cargo_first then Events.SerialEventUnitDestroyed(owner, id) end
  return new
end
function step_reset() trace, errs = {}, {} end
""" % {'W': W, 'H': H, 'CITY': CITY}


class World:
    """One of the two files in its own Lua, on its own copy of the game."""

    def __init__(self, src):
        self.rt = lupa51.LuaRuntime()
        self.rt.execute(MOCKS)
        self.g = self.rt.globals()
        self.g.load_file(src)
        self.load_errors = list(self.g.errs.values())

    def do(self, op):
        kind, *a = op
        self.g.step_reset()
        if kind == 'kill':
            owner, uid, late = a
            self.g.kill(owner, uid, self.rt.table(*late))
        else:
            self.g[kind](*a)
        return list(self.g.trace.values()), list(self.g.errs.values())

    @property
    def deadcalls(self):
        return int(self.g.deadcalls)

    @property
    def lookups(self):
        return int(self.g.lookups)

    @property
    def game_calls(self):
        """Calls into the game: unit methods and Player:GetUnitByID (each crosses to the server on the 64-bit path)."""
        return int(self.g.unitcalls) + int(self.g.lookups)


class Model:
    """The units alive, as the generator of random events sees them (both worlds number units alike)."""

    def __init__(self):
        self.units = {}      # id -> [owner, kind, carrier id or None]
        self.next = 100

    def created(self, owner, kind):
        uid = self.next
        self.next += 1
        self.units[uid] = [owner, kind, None]
        return uid

    def of(self, pred):
        return sorted(u for u, v in self.units.items() if pred(v))


def random_op(rng, m):
    """One event of a game in which every unit stays alive until its SerialEventUnitDestroyed (no late events)."""
    while True:
        k = rng.randrange(12)
        free = m.of(lambda v: v[2] is None)
        if k < 3 or not free:
            owner, kind = rng.randrange(2), rng.choice(['mil', 'mil', 'civ', 'air', 'carrier'])
            uid = m.created(owner, kind)
            return ('create', owner, kind, rng.randrange(W * H))
        if k == 3:
            uid = rng.choice(free)
            return ('move', m.units[uid][0], uid, rng.randrange(W * H))
        if k == 4:
            air = m.of(lambda v: v[1] == 'air' and v[2] is None)
            if air:
                uid = rng.choice(air)
                carriers = m.of(lambda v, o=m.units[uid][0]: v[1] == 'carrier' and v[0] == o)
                if carriers:
                    c = rng.choice(carriers)
                    m.units[uid][2] = c
                    return ('load', m.units[uid][0], uid, c)
            continue
        if k == 5:
            cargo = m.of(lambda v: v[2] is not None)
            if cargo:
                uid = rng.choice(cargo)
                m.units[uid][2] = None
                return ('unload', m.units[uid][0], uid)
            continue
        uid = rng.choice(sorted(m.units))
        owner, kind, _ = m.units[uid]
        if k == 6 and kind in ('mil', 'civ') and uid in free:
            return ('embark', owner, uid)
        if k == 7 and kind == 'mil':
            return ('fortify', owner, uid, rng.randrange(3))
        if k == 8 and kind == 'mil':
            return ('garrison', owner, uid, rng.random() < 0.5)
        if k == 9:
            return ('select_unit', owner, uid, rng.random() < 0.6)
        if k == 10:
            return ('damage', owner, uid, rng.choice([0, 10, 50, 90]))
        if k == 11:
            for c in [u for u, v in m.units.items() if v[2] == uid]:
                del m.units[c]                     # the cargo dies with its carrier
            del m.units[uid]
            return ('kill', owner, uid, [])


def run_pair(a_src, b_src, seeds, length=60):
    """The first (seed, step, op, a, b) at which the two files call the controls differently or a handler fails; and
    the number of control calls compared."""
    calls = 0
    for seed in seeds:
        rng = random.Random(seed)
        a, b, m = World(a_src), World(b_src), Model()
        if a.load_errors or b.load_errors:
            return (seed, -1, 'load', a.load_errors, b.load_errors), calls
        for i in range(length):
            op = random_op(rng, m)
            ra, rb = a.do(op), b.do(op)
            calls += len(ra[0])
            if ra != rb or ra[1] or a.deadcalls or b.deadcalls:
                return (seed, i, op, ra, rb), calls
    return None, calls


def setup_world(src):
    """Player 0: a military unit and a settler beside the city, a carrier with two aircraft on board, on plot 2."""
    w = World(src)
    ids = {}
    ids['mil'] = int(w.g.create(0, 'mil', 4))
    ids['civ'] = int(w.g.create(0, 'civ', 6))
    ids['carrier'] = int(w.g.create(0, 'carrier', 2))
    ids['air1'] = int(w.g.create(0, 'air', 2))
    ids['air2'] = int(w.g.create(0, 'air', 2))
    w.g.load(0, ids['air1'], ids['carrier'])
    w.g.load(0, ids['air2'], ids['carrier'])
    w.g.move(0, ids['mil'], 1)                 # every flag has its plot (m_Plot) now
    assert not list(w.g.errs.values()) and not w.deadcalls
    return w, ids


class TestSameFlags(unittest.TestCase):
    def test_both_files_load(self):
        for src in (RELEASE, FIXED):
            self.assertEqual(World(src).load_errors, [])

    def test_same_control_calls_while_every_unit_is_alive(self):
        diff, calls = run_pair(RELEASE, FIXED, range(150))
        self.assertIsNone(diff, f'the fixed file differs from the release (seed, step, op, release, fixed): {diff}')
        self.assertGreater(calls, 30000, 'too few control calls were compared')

    def test_the_comparison_sees_a_change(self):
        # negative control: mutations of the fixed file that change what a live unit's flag shows are caught
        for name, old, new in (
                ('carrier kept as id, owner', "flag.m_CarrierOwner, flag.m_CarrierID = owner, id",
                 "flag.m_CarrierOwner, flag.m_CarrierID = id, owner"),
                ('new carrier looked up by the cargo', "\t\t\tlocal newCarrier = g_UnitFlags[ flag.m_CarrierOwner ]"
                 "[ flag.m_CarrierID ]\n", "\t\t\tlocal newCarrier = g_UnitFlags[ flag.m_PlayerID ][ flag.m_UnitID ]\n"),
                ('old carrier count not updated', "\t\t\tif previous then\n", "\t\t\tif false then\n"),
                ('flag type from the wrong unit', "\tlocal unit = flag.m_Player:GetUnitByID( flag.m_UnitID )\n"
                 "\tif not unit then return end\n\tlocal textureName",
                 "\tlocal unit = flag.m_Player:GetUnitByID( flag.m_UnitID + 1 )\n"
                 "\tif not unit then return end\n\tlocal textureName")):
            with self.subTest(mutation=name):
                self.assertEqual(FIXED.count(old), 1, name)
                diff, _ = run_pair(RELEASE, FIXED.replace(old, new), range(60))
                self.assertIsNotNone(diff, f'the mutation "{name}" was not caught')


class TestUnitAlreadyGone(unittest.TestCase):
    """An event that arrives for a unit the game has already deleted, before SerialEventUnitDestroyed."""

    def late(self, src, unit, events):
        w, ids = setup_world(src)
        trace, errs = w.do(('kill', 0, ids[unit], events))
        return w, trace, errs

    def check(self, unit, events):
        """The release's file fails on the late events; the fixed file calls no deleted unit, and draws exactly what both
        files draw when no event comes late, apart from the flag's move to the position the game sends."""
        _, _, errs_r = self.late(RELEASE, unit, events)
        self.assertTrue(errs_r and all('Invalid instance!' in e for e in errs_r), errs_r)   # the bug, first
        w, trace, errs = self.late(FIXED, unit, events)
        self.assertEqual((errs, w.deadcalls), ([], 0))
        _, plain_r, errs_pr = self.late(RELEASE, unit, [])
        _, plain_f, errs_pf = self.late(FIXED, unit, [])
        self.assertEqual((plain_r, errs_pr, errs_pf), (plain_f, [], []))
        self.assertEqual([t for t in trace if ':SetWorldPositionVal(' not in t], plain_f)
        return trace

    def test_move_queue_event_of_a_killed_unit(self):        # FinishMove
        self.check('mil', ['move'])

    def test_teleport_event_of_a_killed_unit(self):          # FinishMove through SerialEventUnitTeleportedToHex
        self.check('mil', ['teleport'])

    def test_action_event_of_a_settler_that_founded_a_city(self):   # UpdateFlagType (0638's error at 5.4.8's line 531)
        self.check('civ', ['action'])

    def test_embark_event_of_a_killed_unit(self):            # UpdateFlagType
        self.check('mil', ['embark'])

    def test_position_event_of_a_killed_unit(self):
        # the flag still moves to the position the game sends (both files), then the fixed file stops
        trace = self.check('mil', ['position'])
        self.assertTrue(any(':SetWorldPositionVal(100,0,35)' in t for t in trace), trace)

    def test_all_late_events_together(self):
        self.check('mil', ['move', 'action', 'position', 'embark', 'teleport'])

    def test_carrier_upgraded_with_aircraft_on_board(self):
        for cargo_first in (False, True):
            with self.subTest(cargo_first=cargo_first):
                wr, ids = setup_world(RELEASE)
                wr.g.step_reset()
                wr.g.upgrade(0, ids['carrier'], cargo_first)
                errs_r = list(wr.g.errs.values())
                self.assertTrue(errs_r and all('Invalid instance!' in e for e in errs_r), errs_r)
                w, ids = setup_world(FIXED)
                w.g.step_reset()
                new = int(w.g.upgrade(0, ids['carrier'], cargo_first))
                self.assertEqual((list(w.g.errs.values()), w.deadcalls), ([], 0))
                trace = list(w.g.trace.values())
                # the new carrier's flag shows its two aircraft
                self.assertTrue(any(t.endswith(':SetText(2)') and '.Cargo:' in t for t in trace), trace)
                self.assertGreater(new, ids['air2'])

    def test_the_game_goes_on_without_errors(self):
        # after each late event the fixed file keeps working through a random game
        for unit, events in (('mil', ['move', 'action', 'position', 'embark', 'teleport']), ('civ', ['action'])):
            w, ids = setup_world(FIXED)
            w.do(('kill', 0, ids[unit], events))
            m = Model()
            m.next = 105
            for uid, kind in ((ids['mil'], 'mil'), (ids['civ'], 'civ'), (ids['carrier'], 'carrier'),
                              (ids['air1'], 'air'), (ids['air2'], 'air')):
                if uid != ids[unit]:
                    m.units[uid] = [0, kind, ids['carrier'] if kind == 'air' else None]
            rng = random.Random(5644)
            for _ in range(80):
                _, errs = w.do(random_op(rng, m))
                self.assertEqual(errs, [])
            self.assertEqual(w.deadcalls, 0)

    def test_without_the_unit_guard_the_fixed_file_fails(self):
        # negative control: the guard of FinishMove is what keeps the fixed file from failing
        guard = "\tlocal unit = flag.m_Player:GetUnitByID( flag.m_UnitID )\n\tif not unit then return end\n" \
                "\tlocal transportUnit"
        self.assertEqual(FIXED.count(guard), 1)
        w, ids = setup_world(FIXED.replace(guard, guard.replace("\tif not unit then return end\n", "")))
        _, errs = w.do(('kill', 0, ids['mil'], ['move']))
        self.assertTrue(errs)


class TestTheEdits(unittest.TestCase):
    def test_written_for_release_5_5_1_only(self):
        for fix_id in (FIX_ID, PLOTHELP_ID):
            self.assertEqual([f['release'] for f in vp_own_fixes.OWN_FIXES if f['id'] == fix_id], ['Release-5.5.1'])
            self.assertEqual(vp_own_fixes.by_id(fix_id, 'Release-5.5.1')['author'], 'OberjarlMagnus')

    def test_no_unit_object_is_kept(self):
        self.assertIn('flag.m_Unit = unit', RELEASE)
        for kept in ('flag.m_Unit\n', 'flag.m_Unit:', 'flag.m_Unit =', 'm_TransportUnit', '.m_Unit:GetCargo',
                     'oldCarrier.CargoBG:SetHide( true )'):
            self.assertNotIn(kept, FIXED, kept)

    def test_the_edits_are_the_only_change(self):
        for fix, blob in ((FIX, BLOB), (PLOTHELP, git_show(PLOTHELP['release'], PLOTHELP['path']))):
            release = blob.decode('utf-8')
            fixed = vp_own_fixes.apply(fix, blob).decode('utf-8')
            back = fixed
            for old, new in reversed(fix['edits']):
                self.assertEqual(back.count(new), 1, fix['id'])
                back = back.replace(new, old)
            self.assertEqual(back, release)
            with self.assertRaises(vp_own_fixes.EditRefused):          # applies once only
                vp_own_fixes.apply(fix, fixed.encode('utf-8'))
            compiles = lupa51.LuaRuntime().eval('function(s) local f, e = loadstring(s); return f ~= nil, e end')
            ok, err = compiles(fixed)
            self.assertTrue(ok, f"{fix['id']} does not compile: {err}")

    def test_only_one_of_the_two_unit_flag_fixes_can_ship(self):
        gone = vp_own_fixes.by_id('eui-unitflags-gone', 'Release-5.5.1')
        for pair in ((gone, FIX), (FIX, gone)):
            with self.assertRaises(vp_own_fixes.EditRefused):
                vp_own_fixes.apply(vp_own_fixes.joined(pair), BLOB)


class TestPlotHelp(unittest.TestCase):
    def test_same_improvement_with_fewer_lookups(self):
        old = PLOTHELP['edits'][0][0].strip()
        new = PLOTHELP['edits'][0][1].strip()
        lua = lupa51.LuaRuntime()
        lua.execute("""
            lookups = 0
            GameInfo = { Improvements = setmetatable({ IMPROVEMENT_FARM = { ID = 1 } },
                { __index = function(t, k) lookups = lookups + 1; return nil end }) }
        """)
        for src in (old, new):
            lua.execute('function f(buildImprovementType) %s return buildImprovement end' % src)
            g = lua.globals()
            g.lookups = 0
            farm, none, unknown = g.f('IMPROVEMENT_FARM'), g.f(None), g.f('IMPROVEMENT_NONE_SUCH')
            self.assertEqual(farm['ID'], 1)
            self.assertIsNone(none)
            self.assertIsNone(unknown)
            if src is old:
                self.assertEqual(g.lookups, 2)    # -1 and the unknown type
            else:
                self.assertEqual(g.lookups, 1)    # the unknown type only


class TestNotShipped(unittest.TestCase):
    """D420: off until the owner's OK. No installer carries either fix: no release ships it, the table has no row."""

    def test_no_release_ships_them(self):
        for fix_id in (FIX_ID, PLOTHELP_ID):
            self.assertIs(vp_own_fixes.by_id(fix_id, 'Release-5.5.1').get('shipped', True), False)
            for release in vp_lua_fixes.RELEASES:
                ids = [i for f in vp_own_fixes.for_release(release) for i in f['id'].split(vp_own_fixes.JOIN)]
                self.assertNotIn(fix_id, ids, release)

    def test_no_table_row(self):
        rows = vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
        for fix_id in (FIX_ID, PLOTHELP_ID):
            self.assertEqual([r for r in rows if fix_id in (r.get('own') or '').split(vp_own_fixes.JOIN)], [])
        self.assertEqual([r for r in rows if r['path'] in ('LUA/UnitFlagManager.lua', 'LUA/PlotHelpManager.lua')], [])


if __name__ == '__main__':
    unittest.main()
