-- standin.lua - stand-ins for the game's interface, for the offline test of proxy/ui/VP64OptionsMenu (ticket 5735).
-- The controls are made from the screen's own XML (fixture.py turns it into a Lua table), so a control or an instance the Lua
-- names and the XML lacks is an error, as is a method the game's own screens never call on that kind of control
-- (control_methods.py, read 2026-12-18 from the EXE's Assets: names only), a global the game does not give, and a global
-- the screen writes. Written for this repository. SPDX-License-Identifier: GPL-3.0-or-later

local S = {}

local COMMON = { "SetHide", "IsHidden", "SetSizeVal", "SetSizeY", "GetSizeY", "SetOffsetVal", "ReprocessAnchoring" }
local OF_KIND = {
	Label = { "SetText", "GetText", "SetToolTipString" },
	Button = { "RegisterCallback", "SetDisabled", "SetText", "SetAlpha", "SetToolTipString" },
	GridButton = { "RegisterCallback", "SetDisabled", "SetText", "SetAlpha", "SetToolTipString" },
	CheckBox = { "SetCheck", "IsChecked", "RegisterCheckHandler", "SetDisabled", "SetAlpha" },
	EditBox = { "SetText", "GetText", "TakeFocus" },
	Stack = { "CalculateSize" },
	ScrollPanel = { "CalculateInternalSize", "SetScrollValue" },
	Container = {}, Box = {}, Grid = {}, Image = {},
}
for _, k in ipairs({ "Button", "GridButton" }) do table.insert(OF_KIND[k], "ChangeParent") end

-- text as the player reads it: the colour tags gone, the line tag a line break; any other square bracket is a fault
function S.Read(s)
	s = string.gsub(s, "%[COLOR_[A-Z_]+%]", "")
	s = string.gsub(s, "%[ENDCOLOR%]", "")
	s = string.gsub(s, "%[NEWLINE%]", "\n")
	if string.find(s, "[%[%]]") then error("a square bracket reaches the interface: " .. s, 0) end
	return s
end

-- about the size the game gives: 8 px a character, 20 px a line
local function TextHeight(c)
	local per = math.floor((tonumber(c.attr.WrapWidth) or 100000) / 8)
	local lines = 0
	for line in string.gmatch(S.Read(c.text) .. "\n", "(.-)\n") do lines = lines + math.max(1, math.ceil(#line / per)) end
	return lines * 20
end

local METHOD = {}
function METHOD.SetHide(c, hide)
	if type(hide) ~= "boolean" then error("SetHide takes true or false", 0) end
	c.hidden = hide
end
function METHOD.IsHidden(c) return c.hidden end
function METHOD.SetSizeVal(c, w, h) c.w, c.h = assert(w), assert(h) end
function METHOD.SetSizeY(c, h) c.h = assert(h) end
function METHOD.GetSizeY(c) return c.kind == "Label" and TextHeight(c) or c.h end
function METHOD.SetOffsetVal(c, x, y) c.x, c.y = assert(x), assert(y) end
function METHOD.ReprocessAnchoring(c) end
-- out of the old parent's children, then the last of the new one's; also when both are the same
function METHOD.ChangeParent(c, to)
	for i, k in ipairs(c.parent and c.parent.kids or {}) do
		if k == c then table.remove(c.parent.kids, i) break end
	end
	c.parent = assert(to)
	to.kids[#to.kids + 1] = c
end
function METHOD.SetText(c, s)
	if type(s) ~= "string" then error("SetText takes a string, got " .. type(s), 0) end
	if c.kind ~= "EditBox" then S.Read(s) end
	c.text = s
end
function METHOD.GetText(c) return c.text end
function METHOD.SetToolTipString(c, s) c.tip = s end
function METHOD.RegisterCallback(c, event, f) assert(event == 1 and type(f) == "function"); c.onclick = f end
function METHOD.SetDisabled(c, off)
	if type(off) ~= "boolean" then error("SetDisabled takes true or false", 0) end
	c.disabled = off
end
function METHOD.SetAlpha(c, a) c.alpha = a end
-- the careful side: the game's own SetCheck is taken to call the handler too
function METHOD.SetCheck(c, on) c.checked = on and true or false; if c.oncheck then c.oncheck(c.checked) end end
function METHOD.IsChecked(c) return c.checked end
function METHOD.RegisterCheckHandler(c, f) c.oncheck = f end
function METHOD.TakeFocus(c) S.focus = c end
function METHOD.CalculateSize(c) c.calculated = (c.calculated or 0) + 1 end
function METHOD.CalculateInternalSize(c) c.calculated = (c.calculated or 0) + 1 end
function METHOD.SetScrollValue(c, v) c.scroll = v end

local CLASS = {}
for kind, names in pairs(OF_KIND) do
	local m = {}
	for _, n in ipairs(COMMON) do m[n] = METHOD[n] end
	for _, n in ipairs(names) do m[n] = METHOD[n] end
	CLASS[kind] = { __index = function(_, k) return m[k] or error("a " .. kind .. " has no " .. tostring(k), 2) end }
end

-- a control from an XML element { kind, attr, kids }; ids collects the named ones
local function Make(el, parent, ids)
	if not CLASS[el.kind] then error("unknown element " .. el.kind, 0) end
	local a = el.attr
	local c = { kind = el.kind, attr = a, kids = {}, hidden = a.Hidden == "1", disabled = false, checked = a.IsChecked == "1",
		text = a.String or "", alpha = 1, w = 0, h = 0, x = 0, y = 0, parent = parent or false, id = a.ID or false,
		tip = false, onclick = false, oncheck = false, scroll = false, calculated = false }
	if a.Size then c.w, c.h = string.match(a.Size, "^(%-?%d+),(%-?%d+)$"); c.w, c.h = tonumber(c.w), tonumber(c.h) end
	if a.Offset then c.x, c.y = string.match(a.Offset, "^(%-?%d+),(%-?%d+)$"); c.x, c.y = tonumber(c.x), tonumber(c.y) end
	setmetatable(c, CLASS[el.kind])
	if parent then parent.kids[#parent.kids + 1] = c end
	if a.ID then
		if ids[a.ID] then error("the ID " .. a.ID .. " is there twice", 0) end
		ids[a.ID] = c
	end
	for _, k in ipairs(el.kids) do Make(k, c, ids) end
	return c
end

function S.Visible(c)
	while c do
		if c.hidden then return false end
		c = c.parent
	end
	return true
end

-- a click of the player's; false when it cannot land
function S.Click(c)
	if not S.Visible(c) or c.disabled then return false end
	if c.kind == "CheckBox" then
		c.checked = not c.checked
		if c.oncheck then c.oncheck(c.checked) end
	elseif c.onclick then
		c.onclick()
	end
	return true
end

function S.Text(c) return S.Read(c.text) end

-- A game: the Esc menu and the Options screen (or without them), one loaded screen. o: xml, screen (path), parents.
function S.Game(o)
	local g = { popups = {}, loaded = false }
	local function Plain(kind, w, h) return Make({ kind = kind, attr = { Size = w .. "," .. h }, kids = {} }, nil, {}) end
	g.tree = {}
	-- without: ids this menu does not have
	function g.AddGameMenu(without)
		local stack = Plain("Stack", 320, 225)
		g.tree["/InGame/GameMenu/MainStack"] = stack
		g.tree["/InGame/GameMenu/MainContainer"] = Plain("Container", 320, 295)
		for _, id in ipairs({ "RestartGameButton", "QuickSaveButton", "SaveGameButton", "LoadGameButton", "OptionsButton",
			"RetireButton", "MainMenuButton", "ExitGameButton" }) do
			if not (without and without[id]) then
				local b = Plain("GridButton", 320, 45)
				b.id = id
				if id ~= "MainMenuButton" and id ~= "ExitGameButton" then b:ChangeParent(stack) end
				g.tree["/InGame/GameMenu/" .. id] = b
			end
		end
	end
	function g.AddOptions() g.tree["/InGame/GameMenu/OptionsMenu_InGame"] = Plain("Container", 1024, 768) end

	local ids = {}
	local root = Make({ kind = "Container", attr = {}, kids = o.xml.controls }, nil, ids)
	g.root, g.ids = root, ids
	local ctx = {}
	function ctx.SetHide(_, hide) root.hidden = hide end
	function ctx.IsHidden() return root.hidden end
	function ctx.SetShowHideHandler(_, f) g.showhide = f; f(root.hidden, true) end
	function ctx.SetInputHandler(_, f) g.input = f end
	function ctx.SetUpdate(_, f) g.update = f end
	function ctx.ClearUpdate() g.update = nil end
	function ctx.LookUpControl(_, path) return g.tree[path] end
	function ctx.BuildInstanceForControl(_, name, t, parent)
		local el = o.xml.instances[name] or error("the XML has no instance " .. tostring(name), 2)
		if #el ~= 1 then error("the instance " .. name .. " has more than one root", 2) end
		Make(el[1], assert(parent), t)
		setmetatable(t, { __index = function(_, k) error(name .. " has no control " .. tostring(k), 2) end })
	end
	ctx = setmetatable(ctx, { __index = function(_, k) error("ContextPtr has no " .. tostring(k), 2) end })
	g.ctx = ctx

	local attach = {}
	local env = {
		ContextPtr = ctx,
		Controls = setmetatable({}, { __index = function(_, k) return ids[k] or error("the XML has no control " .. tostring(k), 2) end }),
		UIManager = {
			QueuePopup = function(_, c, prio)
				assert(c == ctx and prio == 99)
				if not root.hidden then return end
				g.popups[#g.popups + 1] = "ours"
				root.hidden = false
				g.showhide(false, false)
			end,
			DequeuePopup = function(_, c)
				assert(c == ctx)
				if g.popups[#g.popups] ~= "ours" then error("our screen is not on top", 0) end
				g.popups[#g.popups] = nil
				root.hidden = true
				g.showhide(true, false)
			end,
		},
		PopupPriority = { InGameUtmost = 99 }, Mouse = { eLClick = 1 },
		Keys = { VK_ESCAPE = 27, VK_RETURN = 13 }, KeyEvents = { KeyDown = 256, KeyUp = 257 },
		LuaEvents = { VP64MenuAttach = { Add = function(f) attach[#attach + 1] = f end } },
	}
	for _, n in ipairs({ "string", "table", "math", "pairs", "ipairs", "next", "pcall", "type", "tostring", "tonumber" }) do env[n] = _G[n] end
	setmetatable(env, {
		__index = function(_, k) error("the screen reads the global " .. tostring(k), 2) end,
		__newindex = function(_, k) error("the screen writes the global " .. tostring(k), 2) end,
	})
	function g.Load()
		local f = assert(loadfile(o.screen))
		setfenv(f, env)
		f()
		g.loaded = true
	end
	function g.Attach(vp64, try)
		local rec = { try = try or 1 }
		for _, f in ipairs(attach) do f(vp64, rec) end
		return rec
	end
	g.handlers = attach

	-- the Esc menu, and from it the game's Options, as popups below ours
	function g.OpenEscMenu() g.popups[#g.popups + 1] = "GameMenu" end
	function g.OpenOptions() g.popups[#g.popups + 1] = "Options" end
	-- a key of the player's: the top popup gets it; the game's own menus close on Esc and Enter
	function g.Key(key)
		local top = g.popups[#g.popups]
		if top == "ours" then
			if g.input(256, key, 0) then return end
			top = g.popups[#g.popups - 1]
			if top and (key == 27 or key == 13) then table.remove(g.popups, #g.popups - 1) end
		elseif top and (key == 27 or key == 13) then
			g.popups[#g.popups] = nil
		end
	end
	-- n frames of dt seconds; the patch's side goes first
	function g.Frames(n, dt, before)
		for _ = 1, n do
			if before then before() end
			if g.update then g.update(dt) end
		end
	end
	if o.parents ~= false then g.AddGameMenu(); g.AddOptions() end
	return g
end

-- The patch's side: the VP64 table of live-options.md 4.2 over plain values. o: records, network.
-- .takes: "now" = the next GetState has the value, "held" = only after Take(), "no" = Set refuses.
function S.Patch(records, network, presets)
	local p = { takes = "now", sets = {}, states = 0, revisions = 0, lists = 0, revision = 1, values = {}, held = {}, off = {},
		waits = {}, running = {}, refused = {}, ineffect = {}, effect = 0, network = network or false, byKey = {}, silent = false }
	for _, r in ipairs(records) do p.values[r.key] = r.shipped; p.byKey[r.key] = r end
	function p.Give(key, value)
		if p.values[key] ~= value then p.revision = p.revision + 1 end
		p.values[key] = value
	end
	function p.Take() for k, v in pairs(p.held) do p.Give(k, v) end p.held = {} end
	local function Copy(t) if not t then return nil end local c = {} for k, v in pairs(t) do c[k] = v end return c end
	p.table = {
		Contract = 1, File = "<home>\\Documents\\VP64Options.ini",
		GetList = function() p.lists = p.lists + 1; return records end,
		GetRevision = function() p.revisions = p.revisions + 1; return p.revision, p.effect end,
		GetState = function()
			p.states = p.states + 1
			if p.silent then return nil, "not_ui_thread" end
			return { revision = p.revision, network = p.network, values = Copy(p.values), off = Copy(p.off), waits = Copy(p.waits),
				running = Copy(p.running), refused = Copy(p.refused), ineffect = Copy(p.ineffect) }
		end,
		Set = function(key, value)
			p.sets[#p.sets + 1] = { key = key, value = value }
			local r = p.byKey[key]
			if not r then return false, "unknown option" end
			if r.changeable == false or p.network and r.mp ~= "picture" then return false, "locked" end
			if p.refused[key] and p.refused[key].value == value then return false, p.refused[key].why end
			if p.takes == "no" then return false, "The file cannot be written [disk full]." end
			if p.takes == "nil" then return nil, "not_ui_thread" end
			if p.takes == "raise" then error("raised") end
			if r.kind == "text" then
				if type(value) ~= "string" or #value > r.maxbytes then return false, "not a text of that length" end
			elseif type(value) ~= "number" or value ~= math.floor(value) or value < r.min or value > r.max then
				return false, "outside the range"
			end
			if p.takes == "held" then p.held[key] = value else p.Give(key, value) end
			return true
		end,
	}
	-- ticket 6111: presets = VP64.GetPresets()'s answer; nil = a patch without that function
	if presets then p.table.GetPresets = function() return presets end end
	return p
end

return S
