"""Ticket 5767: the own fixes 'seat-resource-icons' and 'seat-unit-grid' (tools/installer/vp_own_fixes.py, Release-5.5.1):
after a change of the player at the screen (observer mode, AI takeover, hot seat) the map shows the resource icons of the
new player and EUI's grid of unit types the new player's units, as after a load. Own code (GPL-3.0-or-later), impl-5767,
2026-12-18.

    C5_VP_CLONE=<clone> python -X utf8 tools/installer/tests/test_vp_own_fixes_seat.py -v

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa is a failure, not a skip. The release's
files are read from the Community-Patch-DLL clone (C5_VP_CLONE, no default since ticket 5625), read only; a missing clone
or tag is a failure too.

The icons: the whole YieldIconManager.lua of Community Patch (the release's and the fixed one) runs under Lua 5.1 beside a
stand-in for the game's own resource icon file, which is not Vox Populi's and is not quoted here: it keeps a list per
player, filled by the game's "icon created" event while that player is seated (in a hot seat for every human player who
has revealed the plot), and at a change of the player drops all icons and draws the new player's list. The stand-in game
has plots with resources, two civilizations, an observer who sees everything, technologies that show a resource, cities
on resources; events that Lua raises are worked off in a later frame, as in the game (ui-lua-lock-holds.md 7.6).
server/evidence/5767/with_game_file.py runs the same tests with the game's own file of a test copy.
The oracle is a load: the icons of a new session loaded in the same state with the same player seated.

The grid: the whole UnitPanel.lua of EUI's compatibility files runs on stand-ins, the one shipped before this ticket and
the one shipped with it.
"""
from __future__ import annotations

import hashlib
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
RELEASE = 'Release-5.5.1'
ICONS, GRID = (vp_own_fixes.by_id(i, RELEASE) for i in ('seat-resource-icons', 'seat-unit-grid'))
GRID_ROW = 'unitpanel-sort+unitpanel-actions+seat-unit-grid'


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


ICONS_BLOB, PANEL_BLOB = (git_show(RELEASE, f['path']) for f in (ICONS, GRID))
ICONS_OLD = ICONS_BLOB.decode('utf-8')
ICONS_NEW = vp_own_fixes.apply(ICONS, ICONS_BLOB).decode('utf-8')
PANEL_NEW = vp_own_fixes.apply(vp_own_fixes.by_id(GRID_ROW, RELEASE), PANEL_BLOB).decode('utf-8')
# what ships in that file without this ticket's edits
PANEL_OLD = vp_own_fixes.apply(vp_own_fixes.by_id('unitpanel-sort+unitpanel-actions', RELEASE), PANEL_BLOB).decode('utf-8')

W, H = 8, 6
IRON, WINE, RUIN = 0, 1, 2        # iron needs a technology, wine none, an antiquity site (removed in play) another one

# The stand-in game. Players and teams: 0 and 1 civilizations, 2 an observer. The EXE raises its icon events when the
# resource in a plot's message changes (what the active team may see), and at a change of the player the change first.
GAME = r"""
local W, H = @W@, @H@
MAP_W = W
active, hotseat = 0, false
resource, city, revealed, tech = {}, {}, { [0] = {}, [1] = {} }, { [0] = {}, [1] = {} }
calls = 0
local OBSERVER = 2
local NEEDS = { [0] = true, [2] = true }                  -- the resources that a technology shows
local function sees(team, i)                              -- as CvPlot::getResourceType(team)
  local r = resource[i]
  if not r then return -1 end
  if team == OBSERVER or team == -1 or not NEEDS[r] or tech[team][r] then return r end
  return -1
end
local function isrevealed(team, i) return team == OBSERVER or revealed[team][i] == true end

-- events: what Lua raises is worked off in a later frame, in order
local queue, handlers = {}, {}
log = {}
Events = setmetatable({}, { __index = function(t, name)
  local e = { Add = function(f) handlers[name] = handlers[name] or {}; table.insert(handlers[name], f) end }
  setmetatable(e, { __call = function(_, ...)
    queue[#queue + 1] = { name, ... }
    if sync and pumping then                              -- the other thinkable way: an event raised by a handler runs at once
      queue[#queue] = nil
      for _, f in ipairs(handlers[name] or {}) do f(...) end
    end
  end })
  rawset(t, name, e)
  return e
end })
LuaEvents = setmetatable({}, { __index = function(t, name)
  local e = setmetatable({ Add = function() end }, { __call = function() end })
  rawset(t, name, e)
  return e
end })
function pump()
  pumping = true
  while #queue > 0 do
    local q = queue
    queue = {}
    for _, ev in ipairs(q) do
      log[#log + 1] = ev[1]
      for _, f in ipairs(handlers[ev[1]] or {}) do f(unpack(ev, 2, 5)) end
    end
  end
  pumping = false
end

-- getters only: any other method the interface calls is an error
local PLOT = { __index = function(_, k) error("the interface called Plot:" .. tostring(k)) end }
local function counted(f) return function(...) calls = calls + 1; return f(...) end end
local plots = {}
for i = 0, W * H - 1 do
  plots[i] = setmetatable({
    GetX = counted(function() return i % W end),
    GetY = counted(function() return math.floor(i / W) end),
    GetResourceType = counted(function(_, team) return sees(team == nil and -1 or team, i) end),
    IsRevealed = counted(function(_, team) assert(team >= 0); return isrevealed(team, i) end),
    IsCity = counted(function() return city[i] == true end),
    GetRevealedImprovementType = counted(function() return -1 end),
  }, PLOT)
end
Map = { GetNumPlots = function() return W * H end, GetGridSize = function() return W, H end,
        GetPlotByIndex = counted(function(i) return plots[i] end),
        GetPlot = counted(function(x, y) return plots[x + y * W] end),
        PlotXYWithRangeCheck = function() end }
Game = setmetatable({ GetActivePlayer = function() return active end, GetActiveTeam = function() return active end },
                    { __index = function(_, k) error("the interface called Game." .. tostring(k)) end })
Players = {}
for p = 0, 2 do
  Players[p] = { IsHuman = function() if hotseat then return p < 2 end return p == active end,
                 GetTeam = function() return p end }
end
PreGame = { IsHotSeatGame = function() return hotseat end }
GameDefines = { MAX_PLAYERS = 4 }
function ToHexFromGrid(g) return { x = g.x - math.floor(g.y / 2), y = g.y } end
function ToGridFromHex(x, y) return x + math.floor(y / 2), y end
function GridToWorld(x, y) return x, y, 0 end
DB = { Query = function() return function() end end }
Exe = { TryDisableEngineYieldIconManager = function() end }
UI = { RefreshYieldVisibleMode = function() end }
YieldDisplayTypes = { AREA = 1, EMPIRE = 2, CITY_OWNED = 3, CITY_WORKED = 4, CITY_PURCHASABLE = 5, USER_ALL_ON = 6,
                      USER_ALL_OFF = 7, USER_ALL_RESOURCE_ON = 8, USER_ALL_RESOURCE_OFF = 9 }
local ctl = { SetHide = function() end }
Controls = setmetatable({}, { __index = function() return ctl end })
ContextPtr = { GetID = function() return "YieldIconManager" end }
function include() end
local function stack() return { Push = function() end, Pop = function() end, Size = function() return 0 end } end
local function is(name) return function(v) return type(v) == name end end
CPK = { Util = { Stack = { New = stack } }, FP = { Always = function(v) return function() return v end end },
        Type = { IsTable = is("table"), IsNumber = is("number"), IsFunction = is("function") },
        Cache = { Memoize1 = function(f) return f end }, Table = { Empty = function(t) return next(t) == nil end },
        UI = { Control = { Instance = { Make = function() end, Move = function() end } } } }

-- what a resource icon is drawn with
instances = {}
GameInfo = { Resources = setmetatable({}, { __index = function(_, r) return { PortraitIndex = r, IconAtlas = "A" } end }) }
InstanceManager = { new = function()
  return { GetInstance = function()
             local inst = {}
             inst.Anchor = { SetWorldPositionVal = function(_, x, y) inst.x, inst.y = x, y end }
             inst.ResourceIcon = { inst = inst, SetToolTipString = function() end }
             instances[inst] = true
             return inst
           end,
           ReleaseInstance = function(_, inst) instances[inst] = nil end }
end }
function IconHookup(index, _, _, control) control.inst.resource = index end
function GenerateResourceToolTip() return "tip" end
OptionsManager = { GetResourceOn = function() return true end }

function load_file(src, name)
  local f, e = loadstring(src, "=" .. name)
  if not f then error(e) end
  f()
end

-- the EXE's side
local sent = {}                                           -- the resource of each plot as last sent to the interface
local function message(i)                                 -- one plot message: the EXE acts on the difference
  local r = (city[i] or not isrevealed(active, i)) and -1 or sees(active, i)
  if r == (sent[i] or -1) then return end
  local hex = ToHexFromGrid({ x = i % W, y = math.floor(i / W) })
  if r >= 0 then Events.SerialEventRawResourceIconCreated(hex.x, hex.y, -1, r)
  else Events.SerialEventRawResourceIconDestroyed(hex.x, hex.y) end
  sent[i] = r
end
function messages() for i = 0, W * H - 1 do message(i) end; pump() end
function reveal(team, i) revealed[team][i] = true; message(i); pump() end
function setres(i, r) resource[i] = r >= 0 and r or nil; message(i); pump() end
function setcity(i) city[i] = true; message(i); pump() end
function learn(team, r) tech[team][r] = true; if team == active then messages() end end
function seat(p)
  if p == active then return end
  local old = active
  active = p
  Events.GameplaySetActivePlayer(p, old)
  messages()                                              -- the DLL's fog update and dirty plots come after the change
end
function seat_twice(p, q)                                 -- two changes before the interface hears of the first
  Events.GameplaySetActivePlayer(p, active)
  active = p
  for i = 0, W * H - 1 do message(i) end
  Events.GameplaySetActivePlayer(q, p)
  active = q
  messages()
end
function again() Events.GameplaySetActivePlayer(active, active); pump() end
function icons()
  local out = {}
  for inst in pairs(instances) do out[#out + 1] = string.format("%d,%d=%d", inst.x, inst.y, inst.resource) end
  table.sort(out)
  return table.concat(out, " ")
end
"""

# The stand-in for the game's own resource icon file (its behaviour in our words; see the docstring)
STANDIN = r"""
local manager, drawn, lists, width = InstanceManager:new(), {}, {}, MAP_W
local function drop(i)
  if drawn[i] then manager:ReleaseInstance(drawn[i]); drawn[i] = nil end
end
local function draw(i, r)
  drop(i)
  drawn[i] = manager:GetInstance()
  drawn[i].Anchor:SetWorldPositionVal(i % width, math.floor(i / width), 0)
  IconHookup(r, 64, "A", drawn[i].ResourceIcon)
end
local function keep(p, i, r)
  lists[p] = lists[p] or {}
  lists[p][i] = r
end
Events.SerialEventRawResourceIconCreated.Add(function(hx, hy, _, r)
  local x, y = ToGridFromHex(hx, hy)
  local i, plot = x + y * width, Map.GetPlot(x, y)
  if r < 0 then return end
  if PreGame.IsHotSeatGame() then
    for p = 0, GameDefines.MAX_PLAYERS do
      local player = Players[p]
      if player and player:IsHuman() and plot:IsRevealed(player:GetTeam(), false) then
        if player:GetTeam() == Game.GetActiveTeam() then draw(i, r) end
        keep(p, i, r)
      end
    end
  elseif plot:IsRevealed(Game.GetActiveTeam(), false) then
    draw(i, r)
    keep(Game.GetActivePlayer(), i, r)
  end
end)
Events.SerialEventRawResourceIconDestroyed.Add(function(hx, hy)
  local x, y = ToGridFromHex(hx, hy)
  local list = lists[Game.GetActivePlayer()]
  if not Map.GetPlot(x, y):IsRevealed(Game.GetActiveTeam(), false) then return end
  drop(x + y * width)
  if list then list[x + y * width] = nil end
end)
Events.GameplaySetActivePlayer.Add(function(p)
  for i in pairs(drawn) do drop(i) end
  for i, r in pairs(lists[p] or {}) do draw(i, r) end
end)
"""


def game(width=W, height=H):
    rt = lupa51.LuaRuntime()
    rt.execute(GAME.replace('@W@', str(width)).replace('@H@', str(height)))
    return rt


class Session:
    """A running game: the stand-in game, Community Patch's file and the resource icon file in one Lua state."""

    def __init__(self, yield_src, ops=(), hotseat=False, icons_first=False, seat=0):
        self.rt = game()
        self.g = self.rt.globals()
        self.g.hotseat = hotseat
        self.g.active = seat
        files = [(yield_src, 'YieldIconManager'), (STANDIN, 'ResourceIcons')]   # the order of the game's InGame.xml
        for src, name in (reversed(files) if icons_first else files):
            self.g.load_file(src, name)
        for op in ops:
            self.do(op)

    def do(self, op):
        self.g[op[0]](*op[1:])
        return self.icons

    @property
    def icons(self):
        return self.g.icons()

    @property
    def events(self):
        return list(self.g.log.values())


def loaded(history, hotseat=False):
    """The icons after a load: a new session that gets only the state at the end of the history, with its seat."""
    seats = [op[1] for op in history if op[0] == 'seat']
    s = Session(ICONS_OLD, hotseat=hotseat, seat=seats[-1] if seats else 0)
    g = s.g
    for op in history:                      # the state only, no event
        if op[0] == 'reveal':
            g.revealed[op[1]][op[2]] = True
        elif op[0] == 'setres':
            g.resource[op[1]] = op[2] if op[2] >= 0 else None
        elif op[0] == 'setcity':
            g.city[op[1]] = True
        elif op[0] == 'learn':
            g.tech[op[1]][op[2]] = True
    g.messages()                            # then the EXE sends every plot once
    return s.icons


# wine on 3, 10 and 40, iron on 12 and 20, an antiquity site on 30, iron on 33 (a city comes there in two tests)
START = [('setres', 3, WINE), ('setres', 10, WINE), ('setres', 12, IRON), ('setres', 20, IRON), ('setres', 30, RUIN),
         ('setres', 33, IRON), ('setres', 40, WINE), ('learn', 0, IRON)]
KNOWN = START + [('reveal', 0, i) for i in (3, 10, 12, 33)] + [('reveal', 1, i) for i in (3, 10, 12, 20)]
DUG_UP = KNOWN + [('learn', 0, RUIN), ('reveal', 0, 30), ('seat', 1), ('setres', 30, -1), ('seat', 0)]


def at(*plots):
    return sorted(f'{i % W},{i // W}={r}' for i, r in plots)


class TestIcons(unittest.TestCase):
    def check(self, history, want, release_differs=True, hotseat=False):
        """The fixed file shows `want`, which is what a load shows; the release's file does not (or does, when told)."""
        self.assertEqual(sorted(loaded(history, hotseat).split()), want, 'the test expects what a load does not show')
        for first in (False, True):
            with self.subTest(icons_first=first):
                self.assertEqual(sorted(Session(ICONS_NEW, history, hotseat, first).icons.split()), want)
                old = sorted(Session(ICONS_OLD, history, hotseat, first).icons.split())
                (self.assertNotEqual if release_differs else self.assertEqual)(old, want)

    def test_a_player_never_seated_before(self):
        # 1 knows 3, 10, 12 and 20, but not how to see iron
        self.check(KNOWN + [('seat', 1)], at((3, WINE), (10, WINE)))

    def test_back_after_the_first_player_found_a_resource(self):
        # while the observer is seated, 0's explorer reveals the wine of 40
        self.check(KNOWN + [('seat', 2), ('reveal', 0, 40), ('seat', 0)],
                   at((3, WINE), (10, WINE), (12, IRON), (33, IRON), (40, WINE)))

    def test_back_after_the_technology_was_learned(self):
        self.check(KNOWN + [('seat', 2), ('learn', 0, RUIN), ('reveal', 0, 30), ('seat', 0)],
                   at((3, WINE), (10, WINE), (12, IRON), (33, IRON), (30, RUIN)))

    def test_observer_sees_every_resource(self):
        self.check(KNOWN + [('seat', 2)],
                   at((3, WINE), (10, WINE), (12, IRON), (20, IRON), (30, RUIN), (33, IRON), (40, WINE)))

    def test_from_the_observer_to_another_player(self):
        # nothing that only the observer saw stays: no unrevealed plot, no iron
        self.check(KNOWN + [('seat', 2), ('seat', 1)], at((3, WINE), (10, WINE)))

    def test_a_city_hides_its_resource(self):
        self.check(KNOWN + [('setcity', 33), ('seat', 1), ('seat', 0)], at((3, WINE), (10, WINE), (12, IRON)),
                   release_differs=False)

    def test_gone_while_another_player_was_seated(self):
        # the antiquity site that 0 had an icon for is dug up while 1 is seated
        self.check(DUG_UP, at((3, WINE), (10, WINE), (12, IRON), (33, IRON)))

    def test_hot_seat(self):
        # 1 has revealed the iron of 20 that 0 finds later, but cannot see iron
        self.check(KNOWN + [('reveal', 0, 20), ('seat', 1)], at((3, WINE), (10, WINE)), hotseat=True)
        self.check(KNOWN + [('seat', 1), ('seat', 0), ('seat', 1)], at((3, WINE), (10, WINE)), hotseat=True)

    def test_without_a_change_of_the_player_nothing_is_different(self):
        old, new = Session(ICONS_OLD), Session(ICONS_NEW)
        for op in KNOWN + [('reveal', 0, 20), ('setcity', 33), ('setres', 12, -1), ('reveal', 0, 40), ('seat', 0)]:
            self.assertEqual(new.do(op), old.do(op), op)
            self.assertEqual((new.events, new.g.calls), (old.events, old.g.calls), f'{op}: other events or game calls')

    def test_the_order_of_the_two_files_and_of_the_events_does_not_matter(self):
        """Either file's handler first, the raised events run later (as the game does) or at once: the same icons."""
        for history in (KNOWN + [('seat', 1)], KNOWN + [('seat', 2), ('reveal', 0, 40), ('seat', 0)],
                        KNOWN + [('seat', 2), ('seat', 1)], DUG_UP):
            for hot in (False, True):
                for first in (False, True):
                    for sync in (False, True):
                        with self.subTest(history=len(history), hotseat=hot, icons_first=first, sync=sync):
                            s = Session(ICONS_NEW, (), hot, first)
                            s.g.sync = sync
                            for op in history:
                                s.do(op)
                            self.assertEqual(s.icons, loaded(history, hot))

    def test_two_changes_at_once_and_a_change_to_the_same_player(self):
        for first in (False, True):
            for p, q in ((1, 2), (2, 1), (1, 0), (2, 0)):
                s = Session(ICONS_NEW, KNOWN, False, first)
                s.do(('seat_twice', p, q))
                want = loaded(KNOWN + [('seat', q)])
                self.assertEqual(s.icons, want, (p, q))
                s.do(('again',))                # as at a load or a start, when the icons are there already: none twice
                self.assertEqual(s.icons, want, (p, q))

    def test_random_histories(self):
        """After every change of the player the fixed file's icons are a load's; the release's often are not."""
        def ops(rng):
            for _ in range(40):
                k, i = rng.randrange(10), rng.randrange(W * H)
                yield (('reveal', rng.randrange(2), i) if k < 4 else ('seat', rng.randrange(3)) if k < 7 else
                       ('learn', rng.randrange(2), rng.choice([IRON, RUIN])) if k == 7 else
                       ('setcity', i) if k == 8 and rng.random() < 0.3 else ('setres', i, rng.randrange(-1, 3)))
        changes = wrong = 0
        for seed in range(60):
            rng = random.Random(seed)
            hot = seed % 3 == 0
            h = [('setres', i, rng.randrange(3)) for i in rng.sample(range(W * H), 16)]
            new, old = (Session(s, h, hot, seed % 2 == 1) for s in (ICONS_NEW, ICONS_OLD))
            seated = 0
            for op in ops(rng):
                if op == ('seat', seated) or hot and op == ('seat', 2):
                    continue
                h.append(op)
                a, b = new.do(op), old.do(op)
                if op[0] == 'seat':
                    seated = op[1]
                    want = loaded(h, hot)
                    self.assertEqual(a, want, f'seed {seed}, {len(h)} steps, hot seat {hot}')
                    changes += 1
                    wrong += b != want
        print(f"random histories: {changes} changes of the player, the release's file wrong after {wrong}")
        self.assertGreater(changes, 200)
        # the stand-in shows the fault (63 of 371 on 2026-12-18; the bound was set after seeing a first run, not before)
        self.assertGreater(wrong, 50, "the release's file is right too often: the stand-in lacks the fault")

    def test_mutations_are_caught(self):
        mine = ICONS['edits'][0][1]
        self.assertEqual(ICONS_NEW.count(mine), 1)
        cases = [(KNOWN + [('seat', 2), ('seat', 1)], False), (DUG_UP, False), (KNOWN + [('seat', 1)], True),
                 (KNOWN + [('setcity', 33), ('seat', 1), ('seat', 0)], False)]
        for name, old, new in (
                ('every resource', 'plot:GetResourceType(team)', 'plot:GetResourceType()'),
                ('cities', ' and not plot:IsCity()', ''),
                ('nothing taken back', 'if is_shown or resource_icon_plots[idx] then', 'if is_shown then'),
                ('the first plots left out', 'for idx = 0,', 'for idx = 4,'),
                ('grid for hex', 'ToHexFromGrid({ x = plot:GetX(), y = plot:GetY() })',
                 '{ x = plot:GetX(), y = plot:GetY() }')):
            with self.subTest(mutation=name):
                self.assertEqual(mine.count(old), 1)
                src = ICONS_NEW.replace(mine, mine.replace(old, new))
                self.assertTrue(any(Session(src, h, hot).icons != loaded(h, hot) for h, hot in cases), 'not caught')
        # an unrevealed plot: the game's own file would drop it again, so the events themselves are compared
        src = ICONS_NEW.replace(mine, mine.replace('resource >= 0 and plot:IsRevealed(team, false)', 'resource >= 0'))
        created = [Session(s, KNOWN + [('seat', 1)]).events.count('SerialEventRawResourceIconCreated')
                   for s in (src, ICONS_NEW)]
        self.assertEqual(created[0] - created[1], 1)        # the wine of 40, which 1 has not revealed

    def test_calls_on_a_huge_map(self):
        """128 x 80 plots, 1,500 resources that the new player knows: the getters of one change of the player."""
        g = game(128, 80).globals()
        g.load_file(ICONS_NEW, 'YieldIconManager')
        for i in random.Random(5767).sample(range(128 * 80), 1500):
            g.resource[i] = WINE
            g.revealed[1][i] = True
        g.calls = 0
        g.active = 1
        g.Events.GameplaySetActivePlayer(1, 0)
        g.pump()
        self.assertEqual(g.calls, 2 * 128 * 80 + 5 * 1500)


# EUI's unit panel on stand-ins: what it asks for that does not matter here gets an answer that answers everything; the
# units, the options, the unit kinds and the grid's controls are real.
PANEL_GAME = r"""
local ANY = {}
local function any() return setmetatable({}, ANY) end
ANY.__index = function(t, k)
  if type(k) == "number" then return nil end
  local v = any()
  rawset(t, k, v)
  return v
end
ANY.__call = any
ANY.__concat = function() return "x" end
for _, op in ipairs{ "__add", "__sub", "__mul", "__div", "__unm", "__mod" } do ANY[op] = function() return 1 end end

local METHODS = {
  ChangeParent = function(self, p)
    if self.parent then self.parent.children[self] = nil end
    self.parent = p
    p.children[self] = true
  end,
  GetNumChildren = function(self) local n = 0; for _ in pairs(self.children) do n = n + 1 end; return n end,
  SetWrapWidth = function(self, w) self.wrap = w end,
  SetText = function(self, s) self.text = tostring(s) end,
  SetHide = function(self, b) self.hidden = b end,
  IsHidden = function(self) return self.hidden == true end,
  SetVoid1 = function(self, v) self.void1 = v end,
  GetVoid1 = function(self) return self.void1 end,
  GetSizeVal = function() return 64, 64 end,
  GetSizeX = function() return 64 end,
  GetSizeY = function() return 10 end,
  GetSize = function() return { x = 64, y = 64 } end,
  GetOffsetVal = function() return 0, 0 end,
  GetOffsetX = function() return 0 end,
  GetOffsetY = function() return 0 end,
  GetID = function(self) return self.name end,
  GetToolTipString = function() return "" end,
}
local function nothing() end
local CONTROL = { __index = function(_, k)
  return METHODS[k] or (type(k) == "string" and k:match("^%u") and nothing) or nil
end }
local function control(name) return setmetatable({ children = {}, name = name }, CONTROL) end
local function controls(t)
  return setmetatable(t, { __index = function(u, k)
    if type(k) ~= "string" then return nil end
    local c = control(k)
    rawset(u, k, c)
    return c
  end })
end
Controls = controls({})
local update
ContextPtr = setmetatable({
  BuildInstanceForControl = function(_, _, inst, parent)
    controls(inst)
    inst.Button.inst = inst
    inst.Button:ChangeParent(parent)
  end,
  BuildInstanceForControlAtIndex = function(_, _, inst) controls(inst) end,
  SetUpdate = function(_, f) update = f end,
  ClearUpdate = function() update = nil end,
  IsHidden = function() return false end,
}, { __index = function() return nothing end })
function frame() if update then update() end end
function LookUpControl() return nil end

local handlers = {}
Events = setmetatable({}, { __index = function(t, name)
  local list = {}
  handlers[name] = list
  local e = setmetatable({
    Add = function(f) list[#list + 1] = f end,
    Remove = function(f) for i, g in ipairs(list) do if g == f then table.remove(list, i); return end end end,
  }, { __call = nothing })
  rawset(t, name, e)
  return e
end })
LuaEvents = setmetatable({}, { __index = function(t, k)
  local e = setmetatable({ Add = nothing }, { __call = nothing })
  rawset(t, k, e)
  return e
end })
local function raise(name, ...) for _, f in ipairs({ unpack(handlers[name] or {}) }) do f(...) end end

local INFO = {}
for i = 0, 8 do INFO[i] = { ID = i, Type = "UNIT_" .. i, Description = "U" .. i } end
local units = { [0] = {}, [1] = {}, [2] = {} }
active = 0
local function zero() return 0 end
local function unit(id, kind)
  local is = { GetID = function() return id end, GetUnitType = function() return kind end,
               GetName = function() return "unit" .. id end, GetBuildType = function() return -1 end }
  return setmetatable({}, { __index = function(_, k) return is[k] or zero end })
end
function born(p, id, kind) units[p][id] = unit(id, kind); raise("SerialEventUnitCreated", p, id); frame() end
function dead(p, id) units[p][id] = nil; raise("SerialEventUnitDestroyed", p, id); frame() end
Players = {}
for p = 0, 2 do
  local is = {
    Units = function()
      local ids, n = {}, 0
      for id in pairs(units[p]) do ids[#ids + 1] = id end
      table.sort(ids)
      return function() n = n + 1; return units[p][ids[n]] end
    end,
    Cities = function() return nothing end,
    GetUnitByID = function(_, id) return units[p][id] end,
    GetTeam = function() return p end,
  }
  Players[p] = setmetatable({}, { __index = function(_, k) return is[k] or zero end })
end
local function answering(t, f) return setmetatable(t, { __index = function() return f end }) end
Teams = setmetatable({}, { __index = any })
Game = answering({ GetActivePlayer = function() return active end, GetActiveTeam = function() return active end }, zero)
UI = answering({ GetHeadSelectedUnit = nothing, GetHeadSelectedCity = nothing,
                 GetSelectedUnitID = function() return -1 end, GetUnitPortraitIcon = function() return 0, "A" end }, zero)
UIManager = answering({}, function() return 1920, 1080 end)
local options = {}
Modding = { OpenUserData = function()
  return { GetValue = function(k) return options[k] end, SetValue = function(k, v) options[k] = v end }
end, GetActivatedMods = function() return {} end }
GameInfoTypes = answering({}, -1)
GameDefines = answering({}, 1)
GameInfoActions = {}
OptionsManager = answering({}, function() return false end)
Locale = { ConvertTextKey = tostring, ToUpper = tostring, Lookup = tostring }
for _, n in ipairs{ "ActionSubTypes", "ActivityTypes", "DirectionTypes", "DomainTypes", "Mouse", "OrderTypes", "ReligionTypes",
                    "ResourceUsageTypes", "InfoCornerID" } do
  _G[n] = setmetatable({}, { __index = function(_, k) return k end })
end
YieldTypes = answering({ NUM_YIELD_TYPES = 0 }, 0)
CityAIFocusTypes = {}
Map = answering({}, nothing)
PreGame = answering({}, function() return false end)
TTManager = { GetTypeControlTable = function(_, _, t) controls(t) end }
local function rows(t, step) return setmetatable(t, { __call = step }) end
GameInfo = setmetatable({ Units = rows(INFO, function()
  local i = -1
  return function() i = i + 1; return INFO[i] end
end) }, { __index = function(t, k)
  local v = rows({}, function() return nothing end)
  rawset(t, k, v)
  return v
end })
EUI = { IconLookup = any(), IconHookup = function() return true end, Color = any(), PrimaryColors = any(),
        BackgroundColors = any(), GameInfoCache = GameInfo,
        table = setmetatable({}, { __call = function(_, ...) return { ... } end, __index = table }) }
StackInstanceManager = any
CPK = { Misc = { CustomModOptionEnabled = function() return false end } }
function Vector2(x, y) return { x = x, y = y } end
function Vector4() return {} end
function ToHexFromGrid(g) return g end
include, print = nothing, nothing

function load_panel(src)
  local f, e = loadstring(src, "=UnitPanel.lua")
  if not f then error(e) end
  f()
  raise("SequenceGameInitComplete")
  frame()
end
function seat(p)
  if p == active then return end
  local old = active
  active = p
  raise("GameplaySetActivePlayer", p, old)
  frame()
end
function hide_option(b) options.HideUnitTypes = b and 1 or 0; raise("GameOptionsChanged"); frame() end
-- the grid as shown: each kind with its count
function grid()
  if Controls.UnitTypesPanel.hidden then return "hidden" end
  local out = {}
  for b in pairs(Controls.UnitTypesStack.children) do out[#out + 1] = b.void1 .. "x" .. b.inst.Count.text end
  table.sort(out)
  return table.concat(out, " ")
end
function owned(p)
  local n, out = {}, {}
  for _, u in pairs(units[p]) do n[u:GetUnitType()] = (n[u:GetUnitType()] or 0) + 1 end
  for k, c in pairs(n) do out[#out + 1] = k .. "x" .. c end
  table.sort(out)
  return table.concat(out, " ")
end
"""


class Panel:
    def __init__(self, src, setup=()):
        self.rt = lupa51.LuaRuntime()
        self.rt.execute(PANEL_GAME)
        self.g = self.rt.globals()
        for op in setup:
            self.do(op)
        self.g.load_panel(src)

    def do(self, op):
        self.g[op[0]](*op[1:])

    @property
    def grid(self):
        return self.g.grid()

    @property
    def wrap(self):
        return self.g.Controls.UnitTypesStack.wrap


ARMY = [('born', 0, 1, 0), ('born', 0, 2, 0), ('born', 0, 3, 4), ('born', 1, 1, 2), ('born', 1, 5, 4), ('born', 1, 6, 4),
        ('born', 1, 7, 4)]


class TestGrid(unittest.TestCase):
    def test_the_new_players_units(self):
        old, new = Panel(PANEL_OLD, ARMY), Panel(PANEL_NEW, ARMY)
        for p in (old, new):
            self.assertEqual(p.grid, '0x2 4x1')
            p.do(('seat', 1))
        self.assertEqual(old.grid, '0x2 4x1')          # the fault: the old player's units
        self.assertEqual(new.grid, '2x1 4x3')
        new.do(('born', 0, 9, 7))                      # while 1 is seated, 0 gets a unit
        new.do(('seat', 0))
        self.assertEqual(new.grid, '0x2 4x1 7x1')

    def test_an_observer_has_an_empty_grid_of_one_column(self):
        new = Panel(PANEL_NEW, ARMY)
        new.do(('seat', 2))
        self.assertEqual((new.grid, new.wrap), ('', 64))
        new.do(('seat', 1))
        self.assertEqual(new.grid, '2x1 4x3')

    def test_the_hide_option_is_respected(self):
        p = Panel(PANEL_NEW, ARMY)
        p.do(('hide_option', True))
        p.do(('seat', 1))
        self.assertEqual(p.grid, 'hidden')
        p.do(('hide_option', False))
        self.assertEqual(p.grid, '2x1 4x3')
        p.do(('hide_option', True))
        p.do(('seat', 0))
        self.assertEqual(p.grid, 'hidden')
        p.do(('hide_option', False))
        self.assertEqual(p.grid, '0x2 4x1')

    def test_random_games(self):
        """The fixed grid holds the seated player's units after every step; without a change both files are equal."""
        wrong = same = 0
        for seed in range(40):
            rng = random.Random(seed)
            old, new = Panel(PANEL_OLD, ARMY), Panel(PANEL_NEW, ARMY)
            nid, seat, hidden, changes = 100, 0, False, seed % 2 == 1
            alive = {0: [1, 2, 3], 1: [1, 5, 6, 7]}
            for _ in range(40):
                k, p = rng.randrange(12), rng.randrange(2)
                if k < 5:
                    nid += 1
                    alive[p].append(nid)
                    op = ('born', p, nid, rng.randrange(9))
                elif k < 8 and len(alive[p]) > 1:
                    op = ('dead', p, alive[p].pop(rng.randrange(len(alive[p]))))
                elif k < 9 or not changes:
                    hidden = not hidden
                    op = ('hide_option', hidden)
                else:
                    seat = rng.randrange(3)
                    op = ('seat', seat)
                old.do(op)
                new.do(op)
                self.assertEqual(new.grid, 'hidden' if hidden else new.g.owned(seat), f'seed {seed}, {op}')
                if changes:
                    wrong += old.grid != new.grid
                else:
                    same += 1
                    self.assertEqual((new.grid, new.wrap), (old.grid, old.wrap), f'seed {seed}, {op}')
        self.assertEqual(same, 20 * 40)
        self.assertGreater(wrong, 100)

    def test_mutations_are_caught(self):
        (_, (_, wrap)), line = GRID['edits'], GRID['edits'][0][1][len(GRID['edits'][0][0]):]
        # (`= true` is no mutation: with the option on, nothing is shown that could be wrong, and the grid is built when it
        # goes off)
        for name, new in (('not forgotten', ''), ('taken as shown', '\tg_isHideUnitTypes = false\n')):
            with self.subTest(mutation=name):
                self.assertEqual(PANEL_NEW.count(line), 1)
                p = Panel(PANEL_NEW.replace(line, new), ARMY)
                p.do(('seat', 1))
                first = p.grid
                p.do(('hide_option', True))
                p.do(('seat', 0))
                self.assertNotEqual((first, p.grid), ('2x1 4x3', 'hidden'))
        p = Panel(PANEL_NEW.replace(wrap, wrap.replace(', 1 )', ', 0 )')), ARMY)
        p.do(('seat', 2))
        self.assertNotEqual(p.wrap, 64)


class TestTheRows(unittest.TestCase):
    def test_the_table_the_hashes_and_the_syntax(self):
        rows = {r['own']: r for r in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file'] if r['release'] == RELEASE}
        comp = lupa51.LuaRuntime().eval('function(s) local f, e = loadstring(s, "=file"); return e or "ok" end')
        for own, fix, blob, fixed in ((ICONS['id'], ICONS, ICONS_BLOB, ICONS_NEW), (GRID_ROW, GRID, PANEL_BLOB, PANEL_NEW)):
            row = rows[own]
            self.assertEqual(f"{row['mod']}/{row['path']}", fix['path'])
            self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(blob, 'release')).hexdigest(), row['sha_installed'])
            made = vp_lua_fixes.installed(fixed.encode('utf-8'), 'fixed')
            self.assertEqual((hashlib.sha256(made).hexdigest(), len(made)), (row['sha_fixed'], row['size']))
            self.assertEqual(comp(fixed), 'ok')

    def test_only_release_551_has_them(self):
        for f in (ICONS, GRID):
            self.assertEqual([x['release'] for x in vp_own_fixes.OWN_FIXES if x['id'] == f['id']], [RELEASE])
            self.assertTrue(f.get('shipped', True) and f['changes_game'])
        panel = [(r['release'], r['own']) for r in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
                 if r['path'] == 'LUA/UnitPanel.lua']
        self.assertEqual(panel, [('Release-5.5', 'unitpanel-sort+unitpanel-actions'), (RELEASE, GRID_ROW)])

    def test_any_other_text_is_refused(self):
        for f, blob in ((ICONS, ICONS_BLOB), (GRID, PANEL_BLOB)):
            for old, _new in f['edits']:
                old = old.encode('utf-8')
                for other in (blob.replace(old, b''), blob + old, blob.replace(b'\n', b'\r\n')):
                    with self.assertRaises(vp_own_fixes.EditRefused):
                        vp_own_fixes.apply(f, other)


if __name__ == '__main__':
    unittest.main()
