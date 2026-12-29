-- menu_test.lua - the offline test of the options screen (ticket 5735). Run by test_vp64_menu_ui.py, which sets the global IN:
-- standin, screen, xml_file (paths), xml (the XML as a table), small, real (records; fixture.py). Stock Lua 5.1.
-- Each test starts a game of its own with the screen loaded anew. SPDX-License-Identifier: GPL-3.0-or-later

local S = dofile(IN.standin)
local passed, failed = 0, 0
local current = ""

local function check(name, ok, detail)
	if ok then
		passed = passed + 1
	else
		failed = failed + 1
		print("FAIL " .. current .. ": " .. name .. (detail ~= nil and "  [" .. tostring(detail) .. "]" or ""))
	end
	return ok
end
local function same(name, got, want) return check(name, got == want, "got " .. tostring(got) .. ", want " .. tostring(want)) end
local function has(name, text, part) return check(name, string.find(text, part, 1, true) ~= nil, "no <" .. part .. "> in <" .. text .. ">") end
local function hasnt(name, text, part) return check(name, string.find(text, part, 1, true) == nil, "<" .. part .. "> in <" .. text .. ">") end

local ESC, ENTER = 27, 13
local SAVING, SLOW = "Saving the change", "as soon as it goes on"
local NEXT_LOAD, NEXT_START = "from the next game you start or load", "from the next start of the game"
local PAUSE, HANDOVER = "after a short pause", "usually within half a minute"
local MARKS = { A = false, B = PAUSE, C = HANDOVER, D = NEXT_LOAD, E = NEXT_START, Z = NEXT_START }

local function Plain(s) return (string.gsub(string.gsub(s, "%[", "("), "%]", ")")) end

-- a game with the screen attached; opened unless o.closed
local function New(o)
	o = o or {}
	local g = S.Game({ xml = IN.xml, screen = IN.screen, parents = o.parents })
	local p = S.Patch(o.records or IN.small, o.network, o.presets)
	g.p, g.records = p, o.records or IN.small
	if o.before then o.before(p) end
	g.Load()
	if o.parents ~= false then g.rec = g.Attach(p.table) end
	if not o.closed then g.OpenEscMenu(); g.Button("gamemenu") end
	return g
end
local Game = S.Game
function S.Game(o)
	local g = Game(o)
	function g.Entry(which)
		local parent = g.tree[which == "gamemenu" and "/InGame/GameMenu/MainStack" or "/InGame/GameMenu/OptionsMenu_InGame"]
		local found, n = nil, 0
		for _, k in ipairs(parent.kids) do
			if k.id == "Button" then found, n = found or k, n + 1 end
		end
		return found, n
	end
	-- the Esc menu's entries from top to bottom, the hidden ones left out
	function g.Menu()
		local out = {}
		for _, k in ipairs(g.tree["/InGame/GameMenu/MainStack"].kids) do
			if not k.hidden then out[#out + 1] = k.id == "Button" and "VP64" or string.gsub(k.id, "Button$", "") end
		end
		return table.concat(out, " ")
	end
	function g.Button(which) return S.Click((g.Entry(which))) end
	-- the list: the rows by key, from the order of the records
	function g.Row(key)
		local n = 0
		for _, k in ipairs(g.ids.ListStack.kids) do
			if k.kind == "Button" then
				n = n + 1
				if g.records[n].key == key then
					local r = { row = k }
					for _, c in ipairs(k.kids) do r[c.id] = c end
					return r
				end
			end
		end
		error("no row of " .. key)
	end
	function g.Note(key) local n = g.Row(key).Note return n.hidden and "" or S.Text(n) end
	-- the text in the field of a row without a box
	function g.Field(key) return g.Row(key).Field.kids[1] end
	function g.Value(key) return S.Text(g.Field(key)) end
	function g.Pick(key) return S.Click(g.Row(key).row) end
	function g.Toggle(key) return S.Click(g.Row(key).Check) end
	-- the shown value rows on the right
	function g.Choices()
		local out = {}
		for _, k in ipairs(g.ids.ChoiceStack.kids) do
			if not k.hidden then out[#out + 1] = { pick = k.kids[1], text = k.kids[2], root = k } end
		end
		return out
	end
	function g.Type(text) g.ids.ValueEdit.text = text end
	function g.Set() return S.Click(g.ids.EditSet) end
	function g.Last() return g.p.sets[#g.p.sets] or {} end
	return g
end

local function ByKey(records) local t = {} for _, r in ipairs(records) do t[r.key] = r end return t end
local T = {}

-- ------------------------------------------------------------------------------------------------- loading and attaching

T[#T + 1] = { "load and attach", function()
	local g = New({ closed = true })
	check("hidden after the load", g.root.hidden)
	same("one handler", #g.handlers, 1)
	check("ok", g.rec.ok == true and g.rec.gamemenu == true and g.rec.options == true and g.rec.retry == false, g.rec.err)
	same("nothing asked yet", g.p.states + g.p.lists + #g.p.sets, 0)
	for _, id in ipairs({ "RestartGameButton", "QuickSaveButton", "SaveGameButton", "LoadGameButton", "OptionsButton", "RetireButton",
		"MainMenuButton", "ExitGameButton" }) do
		same(id .. " 40 px", g.tree["/InGame/GameMenu/" .. id].h, 40)
	end
	same("our row 40 px", (g.Entry("gamemenu")).h, 40)
	same("exit to main menu lower", g.tree["/InGame/GameMenu/MainMenuButton"].y, 10)
	for n = 2, 4 do
		local rec = g.Attach(g.p.table, n)
		check("raised again: ok", rec.ok == true and rec.retry == false)
	end
	local _, a = g.Entry("gamemenu")
	local _, b = g.Entry("options")
	check("one button each", a == 1 and b == 1, a .. "," .. b)
end }

T[#T + 1] = { "the place in the Esc menu", function()
	local g = New({ closed = true })
	same("between Options and Retire", g.Menu(), "RestartGame QuickSave SaveGame LoadGame Options VP64 Retire")
	g.Attach(g.p.table, 2)
	same("raised again: the same", g.Menu(), "RestartGame QuickSave SaveGame LoadGame Options VP64 Retire")
	-- the game shows and hides its entries each time the menu opens
	local function Hide(id, off) g.tree["/InGame/GameMenu/" .. id]:SetHide(off) end
	Hide("RetireButton", true)
	same("the start turn, Retire hidden", g.Menu(), "RestartGame QuickSave SaveGame LoadGame Options VP64")
	Hide("RetireButton", false); Hide("RestartGameButton", true)
	same("later turns", g.Menu(), "QuickSave SaveGame LoadGame Options VP64 Retire")
	Hide("QuickSaveButton", true); Hide("LoadGameButton", true)
	same("a network game", g.Menu(), "SaveGame Options VP64 Retire")
	g = New({ closed = true, parents = false })
	g.AddGameMenu({ RetireButton = true }); g.AddOptions()
	local r = g.Attach(g.p.table)
	check("a menu that has no Retire: ours the last", r.ok == true and g.Menu() == "RestartGame QuickSave SaveGame LoadGame Options VP64", g.Menu())
	local line = (g.Entry("gamemenu")).kids[1]
	check("the line over it", line.kind == "Image" and line.id == "Line" and line.attr.Anchor == "C,T" and line.w == 300 and not line.hidden)
end }

T[#T + 1] = { "the parents come later", function()
	local g = New({ closed = true, parents = false })
	local r = g.Attach(g.p.table, 1)
	check("retry, no error", r.ok == false and r.retry == true and r.err == nil and r.gamemenu == false and r.options == false)
	g.AddGameMenu()
	r = g.Attach(g.p.table, 2)
	check("one of two", r.ok == false and r.retry == true and r.gamemenu == true and r.options == false)
	g.AddOptions()
	r = g.Attach(g.p.table, 3)
	check("both", r.ok == true and r.retry == false)
	local _, a = g.Entry("gamemenu")
	same("the first one only once", a, 1)
end }

T[#T + 1] = { "a table of another contract", function()
	local g = New({ closed = true, parents = false })
	g.AddGameMenu(); g.AddOptions()
	g.p.table.Contract = 2
	for _, t in ipairs({ g.p.table, "no table" }) do
		local r = g.Attach(t)
		check("refused with a reason", r.ok == false and r.retry == false and type(r.err) == "string")
	end
	local _, n = g.Entry("gamemenu")
	same("no button", n, 0)
end }

T[#T + 1] = { "an attach that fails", function()
	local g = New({ closed = true, parents = false })
	g.AddGameMenu(); g.AddOptions()
	g.tree["/InGame/GameMenu/MainStack"] = g.tree["/InGame/GameMenu/MainContainer"]   -- a container cannot be calculated
	local r = g.Attach(g.p.table)
	check("the error is told and the other button is there", r.ok == false and type(r.err) == "string" and r.options == true, r.err)
end }

-- ------------------------------------------------------------------------------------------------- what is drawn

local function Drawn(records)
	return function()
		local g = New({ records = records })
		local ids = g.ids
		check("open", not g.root.hidden)
		same("the list asked once", g.p.lists, 1)
		local n, section, sections = 0, nil, 0
		for _, k in ipairs(ids.ListStack.kids) do
			if k.kind == "Button" then
				n = n + 1
				same(records[n].key .. ": under its section", section, records[n].section)
			else
				section = S.Text(k.kids[1])
				sections = sections + 1
			end
		end
		same("a row for every record", n, #records)
		local want, last = 0, nil
		for _, r in ipairs(records) do if r.section ~= last then want = want + 1; last = r.section end end
		same("the sections", sections, want)
		for _, r in ipairs(records) do
			local row, x = g.Row(r.key), 8 + 24 * r.depth
			local title = r.category == "switch" and row.Head or row.Title
			same(r.key .. ": title", S.Text(title), Plain(r.title))
			check(r.key .. ": one title", row.Head.hidden ~= row.Title.hidden and not title.hidden)
			same(r.key .. ": indented by its depth", title.x, x + 40)
			same(r.key .. ": a box for on and off only", row.Check.hidden, r.kind ~= "check")
			if r.kind == "check" then same(r.key .. ": ticked", row.Check.checked, r.shipped ~= 0) end
			same(r.key .. ": can be changed", row.Check.disabled, r.kind == "check" and r.changeable == false)
			local note, mark = g.Note(r.key), MARKS[r.group]
			for _, m in pairs(MARKS) do
				if m and m ~= mark then hasnt(r.key .. ": no other mark", note, m) end
			end
			if mark then has(r.key .. ": its mark", note, mark) end
			local field = r.kind ~= "check"
			same(r.key .. ": a field with an arrow where there is no box", row.Field.hidden, not field)
			if field then
				check(r.key .. ": its value in the field", S.Text(g.Field(r.key)) ~= "" and not string.find(note, "Set to", 1, true), note)
				check(r.key .. ": the field between title and note", row.Field.y >= 30 and row.Field.y + row.Field.h <= row.Note.y and
					row.Field.x + row.Field.w <= row.row.w and row.row.h >= row.Field.y + row.Field.h)
			end
			if note == "" then same(r.key .. ": height", row.row.h, field and 70 or 34)
			else check(r.key .. ": the height holds the note", row.row.h >= row.Note.y + row.Note:GetSizeY(), row.row.h) end
			check(r.key .. ": the note inside the row", row.Note.x + row.Note.attr.WrapWidth <= row.row.w, row.Note.x)
			-- the right side
			g.Pick(r.key)
			check(r.key .. ": chosen", not row.Chosen.hidden and row.Chosen.h == row.row.h)
			same(r.key .. ": right title", S.Text(ids.DetailTitle), Plain(r.title))
			same(r.key .. ": help", S.Text(ids.DetailHelp), Plain(r.help))
			has(r.key .. ": key and section", S.Text(ids.DetailWhere), r.key .. ", in section " .. r.section)
			local shown = g.Choices()
			same(r.key .. ": every value", #shown, #(r.choices or {}))
			for i, c in ipairs(r.choices or {}) do
				has(r.key .. ": the value's whole text", S.Text(shown[i].text), Plain(c.full))
				same(r.key .. ": the value in force marked", shown[i].pick.checked, r.shipped >= c.from and r.shipped <= c.to)
				check(r.key .. ": room for the text", shown[i].root.h >= shown[i].text:GetSizeY())
			end
			local range = r.kind == "text"
			for _, c in ipairs(r.choices or {}) do range = range or c.from < c.to end
			same(r.key .. ": a field for a number or a text", ids.EditRow.hidden, not range)
			check(r.key .. ": nothing to set back", ids.ResetOne.disabled)
		end
		same("no change made by looking", #g.p.sets, 0)
		same("the state asked once", g.p.states, 1)
		for _, k in ipairs(ids.ListStack.kids) do
			if k.kind == "Button" then for _, c in ipairs(k.kids) do
				if c.id == "Note" then
					local t = S.Text(c)
					check("no letter or number of ours", not string.find(t, "[Gg]roup") and not string.find(t, "#%d"), t)
				end
			end end
		end
	end
end
T[#T + 1] = { "every record drawn (made up)", Drawn(IN.small) }
T[#T + 1] = { "every record drawn (the option table)", Drawn(IN.real) }

T[#T + 1] = { "the option table: kinds, groups and network words are there", function()
	local seen = {}
	for _, r in ipairs(IN.real) do seen[r.kind] = true; seen[r.group] = true; seen[r.mp] = true; seen[r.category or "none"] = true end
	for _, w in ipairs({ "check", "choice", "text", "A", "B", "C", "D", "E", "match", "picture", "unknown", "switch", "bugfix", "visual", "gameplay" }) do
		check(w, seen[w])
	end
	check("as many as the table has", #IN.real >= 50, #IN.real)
end }

T[#T + 1] = { "the screen names no option", function()
	for _, path in ipairs({ IN.screen, IN.xml_file }) do
		local f = assert(io.open(path, "rb"))
		local text = f:read("*a")
		f:close()
		for _, r in ipairs(IN.real) do
			check(r.key .. " in " .. path, not string.find(text, "%f[%w]" .. r.key .. "%f[%W]"))
		end
	end
end }

-- every sized control lies in its parent and the frame in 1024x768
T[#T + 1] = { "the frame fits 1024x768", function()
	local g = New({ closed = true })
	local n = 0
	local function Place(c, px, py, pw, ph)
		local h, v = string.match(c.attr.Anchor or "L,T", "^(%a),(%a)$")
		local x = h == "L" and c.x or h == "C" and (pw - c.w) / 2 + c.x or pw - c.w - c.x
		local y = v == "T" and c.y or v == "C" and (ph - c.h) / 2 + c.y or ph - c.h - c.y
		if c.w > 0 and c.h > 0 then
			n = n + 1
			check((c.id or c.kind) .. " inside", x >= 0 and y >= 0 and x + c.w <= pw and y + c.h <= ph, x .. "," .. y .. " " .. c.w .. "x" .. c.h)
		end
		if c.kind == "Stack" then return x, y end
		for _, k in ipairs(c.kids) do Place(k, x, y, c.w, c.h) end
		return x, y
	end
	for _, c in ipairs(g.root.kids) do if c.id ~= "BGBlock" then Place(c, 0, 0, 1024, 768) end end
	check("looked at them", n > 12, n)
	local l, d = g.ids.ListBox, g.ids.DetailBox
	check("list and right side apart", l.x + l.w <= d.x)
	check("above the buttons", math.max(l.y + l.h, d.y + d.h) <= g.ids.Frame.h - g.ids.ResetAll.y - g.ids.ResetAll.h)
end }

-- ------------------------------------------------------------------------------------------------- a change

T[#T + 1] = { "a change is shown when it is in force", function()
	local g = New()
	local row = g.Row("DeltaLoad")
	check("clicked", g.Toggle("DeltaLoad"))
	check("asked for once", #g.p.sets == 1 and g.Last().key == "DeltaLoad" and g.Last().value == 0)
	check("chosen too", not row.Chosen.hidden)
	same("not yet shown as done", row.Check.checked, true)
	has("says so", g.Note("DeltaLoad"), SAVING)
	g.Frames(1, 0.016)
	same("now", row.Check.checked, false)
	hasnt("no waiting text", g.Note("DeltaLoad"), SAVING)
	check("can be set back", not g.ids.ResetOne.disabled)
	S.Click(g.Choices()[1].pick)
	check("the right side sets too", g.Last().value == 1 and #g.p.sets == 2)
	g.Frames(1, 0.016)
	same("and shows", row.Check.checked, true)
end }

T[#T + 1] = { "a click on the field opens the values", function()
	local g = New()
	check("clicked", S.Click(g.Row("DeltaLooks").Field))
	check("chosen", not g.Row("DeltaLooks").Chosen.hidden and S.Text(g.ids.DetailTitle) == "Title of DeltaLooks")
	same("nothing is written", #g.p.sets, 0)
end }

T[#T + 1] = { "a change the game does not take yet", function()
	local g = New()
	local row = g.Row("FixOne")
	g.p.takes = "held"
	g.Toggle("FixOne")
	local states, revisions = g.p.states, g.p.revisions
	g.Frames(170, 1 / 60)
	has("saving", g.Note("FixOne"), SAVING)
	hasnt("not slow before 3 s", g.Note("FixOne"), SLOW)
	same("the old value stays", row.Check.checked, true)
	check("the state about four times a second", g.p.states - states >= 8 and g.p.states - states <= 12, g.p.states - states)
	same("the revision once a frame", g.p.revisions - revisions, 170)
	g.Frames(20, 1 / 60)
	has("the waiting text after 3 s", g.Note("FixOne"), SLOW)
	hasnt("in place of the first", g.Note("FixOne"), SAVING)
	same("still the old value", row.Check.checked, true)
	has("on the right too", S.Text(g.ids.DetailNote), SLOW)
	g.p.Take()
	g.Frames(1, 1 / 60)
	same("taken", row.Check.checked, false)
	hasnt("the text is gone", g.Note("FixOne"), SLOW)
	states = g.p.states
	g.Frames(300, 1 / 60)
	same("quiet: the state is not asked", g.p.states, states)
	-- a long frame: the value is looked at before the time is counted
	g.p.takes = "now"
	g.Toggle("FixOne")
	g.Frames(1, 9)
	hasnt("a slow frame is no waiting", g.Note("FixOne"), SLOW)
end }

T[#T + 1] = { "a value the file already gave", function()
	local g = New()
	g.Pick("FixOne")
	local rev = g.p.revision
	S.Click(g.Choices()[1].pick)
	same("no new revision", g.p.revision, rev)
	g.Frames(20, 1 / 60)
	hasnt("settled without one", g.Note("FixOne"), SAVING)
end }

T[#T + 1] = { "another value comes instead", function()
	local g = New()
	g.p.takes = "held"
	g.Pick("DeltaLooks")
	S.Click(g.Choices()[1].pick)
	g.p.Give("DeltaLooks", 3)
	g.Frames(1, 0.016)
	same("shown", g.Value("DeltaLooks"), "3 = look 3")
	has("and told", g.Note("DeltaLooks"), "another value")
	g.p.Give("BetaRange", 7)
	g.Frames(1, 0.016)
	same("a change from outside is drawn", g.Value("BetaRange"), "7")
end }

T[#T + 1] = { "refusals", function()
	for _, how in ipairs({ { "no", "(disk full)" }, { "nil", "Please try again" }, { "raise", "Please try again" } }) do
		local g = New()
		g.p.takes = how[1]
		g.Toggle("FixOne")
		local note = g.Note("FixOne")
		has(how[1] .. ": told", note, "Not changed: ")
		has(how[1] .. ": why", note, how[2])
		hasnt(how[1] .. ": not waited for", note, SAVING)
		hasnt(how[1] .. ": no inside word", note, "ui_thread")
		same(how[1] .. ": the old value", g.Row("FixOne").Check.checked, true)
		local states = g.p.states
		g.Frames(60, 1 / 60)
		same(how[1] .. ": nothing asked", g.p.states, states)
		has(how[1] .. ": stays", g.Note("FixOne"), "Not changed: ")
		g.p.takes = "now"
		g.Toggle("FixOne")
		hasnt(how[1] .. ": gone with the next try", g.Note("FixOne"), "Not changed: ")
	end
end }

-- ------------------------------------------------------------------------------------------------- locks, greying, marks

local function Locked(records)
	return function()
		local g = New({ records = records, network = true })
		has("the banner", S.Text(g.ids.Banner), "hot seat")
		local locked = 0
		for _, r in ipairs(records) do
			local lock = r.changeable == false or r.mp ~= "picture"
			local row, sets = g.Row(r.key), #g.p.sets
			if lock then
				locked = locked + 1
				has(r.key .. ": the reason", g.Note(r.key), r.changeable == false and "installer" or "network or hot seat game")
				check(r.key .. ": greyed", row.row.alpha < 1)
			else
				hasnt(r.key .. ": free", g.Note(r.key), "Locked")
				same(r.key .. ": not greyed", row.row.alpha, 1)
			end
			if r.kind == "check" then
				same(r.key .. ": its box", g.Toggle(r.key), not lock)
				same(r.key .. ": asked", #g.p.sets - sets, lock and 0 or 1)
			end
			g.Pick(r.key)
			for _, c in ipairs(g.Choices()) do same(r.key .. ": its values", c.pick.disabled, lock) end
			if lock then
				check(r.key .. ": no field", g.ids.EditRow.hidden and not g.Set())
				check(r.key .. ": not set back", g.ids.ResetOne.disabled)
			end
		end
		check("some locked, some free", locked > 1 and locked < #records, locked)
	end
end
T[#T + 1] = { "network or hot seat game (made up)", Locked(IN.small) }
T[#T + 1] = { "network or hot seat game (the option table)", Locked(IN.real) }

T[#T + 1] = { "what the installer sets", function()
	local g = New()
	has("its mark", g.Note("AlphaFixed"), NEXT_START)
	has("the reason", g.Note("AlphaFixed"), "cannot be changed here")
	check("shown as on", g.Row("AlphaFixed").Check.checked and not g.Toggle("AlphaFixed"))
end }

T[#T + 1] = { "options without effect", function()
	local g = New({ before = function(p)
		p.off.LookOne = { why = "switch", by = "SwitchLooks" }
		p.off.AlphaGrandchild = { why = "needs", by = "AlphaChild" }   -- outside the extras too
		p.off.FixTwo = { why = "needs", by = "NotInTheList" }
	end })
	for key, by in pairs({ LookOne = "Title of SwitchLooks", AlphaGrandchild = "Title of AlphaChild", FixTwo = "NotInTheList" }) do
		check(key .. " greyed", g.Row(key).row.alpha < 1)
		has(key .. ": by which option", g.Note(key), "because this is off: " .. by)
	end
	same("others are not", g.Row("FixOne").row.alpha, 1)
	check("can still be changed", g.Toggle("LookOne") and g.Last().key == "LookOne" and g.Last().value == 0)
	g.p.off.LookOne = nil
	g.Toggle("SwitchLooks")
	g.Frames(1, 0.016)
	same("the switch on: not greyed", g.Row("LookOne").row.alpha, 1)
	hasnt("no text", g.Note("LookOne"), "No effect")
end }

T[#T + 1] = { "a value the running game does not use yet", function()
	for _, k in ipairs({ { "DeltaLoad", "load", 1, "1 = on (default)", NEXT_LOAD }, { "DeltaLooks", "start", 2, "2 = look 2", NEXT_START } }) do
		local key = k[1]
		local g = New()
		hasnt(key .. ": nothing before", g.Note(key), "still uses")
		g.Pick(key)
		S.Click(g.Choices()[key == "DeltaLoad" and 2 or 4].pick)
		g.p.waits[key], g.p.running[key] = k[2], k[3]
		g.Frames(1, 0.016)
		local note = g.Note(key)
		has(key .. ": the game's value", note, "This game still uses: " .. k[4])
		has(key .. ": the mark", note, k[5])
		for _, t in ipairs({ SAVING, SLOW, "Not changed", "refused" }) do hasnt(key .. ": a change that worked", note, t) end
		if key == "DeltaLoad" then same("the new value", g.Row(key).Check.checked, false) else same("the new value", g.Value(key), "3 = look 3") end
		g.Frames(300, 1 / 60)
		hasnt(key .. ": not waited for", g.Note(key), SLOW)
		g.p.waits[key], g.p.running[key] = nil, nil
		g.p.revision = g.p.revision + 1
		g.Frames(1, 0.016)
		hasnt(key .. ": the line goes", g.Note(key), "still uses")
		has(key .. ": the mark stays", g.Note(key), k[5])
	end
end }

T[#T + 1] = { "the running game refuses a value", function()
	for _, report in ipairs({ false, "report-[1].txt" }) do
		local key, why = "AlphaChild", "The unit pictures have a fault."
		local g = New({ before = function(p) p.values.AlphaChild = 0 end })
		local row = g.Row(key)
		g.Toggle(key)
		g.Frames(1, 0.016)
		same("taken first", row.Check.checked, true)
		has("the mark says how long", g.Note(key), HANDOVER)
		hasnt("what it waits for is not in the list", g.Note(key), "It waits while")
		has("but on the right", S.Text(g.ids.DetailNote), "It waits while")
		has("with the mark", S.Text(g.ids.DetailNote), HANDOVER)
		g.Frames(60, 0.25)
		g.p.refused[key] = { value = 1, why = why, report = report or nil }
		g.p.Give(key, 0)
		g.Frames(1, 0.016)
		local function Told(when)
			local note = g.Note(key)
			has(when .. ": refused", note, "The game refused the change to: 1 = on (default)")
			has(when .. ": why", note, why)
			if report then has(when .. ": the report", note, "Report file: report-(1).txt") else hasnt(when .. ": no report", note, "Report") end
			same(when .. ": the old value", row.Check.checked, false)
		end
		Told("refused")
		g.Toggle("FixOne")
		g.Frames(1, 0.016)
		Told("another option changed")
		same("that one is", g.Row("FixOne").Check.checked, false)
		g.Key(ESC)
		g.Button("gamemenu")
		Told("opened again")
		g.Toggle(key)
		Told("the same value again")
		local _, times = string.gsub(g.Note(key), "have a fault", "")
		same("the reason once", times, 1)
		hasnt("not waited for", g.Note(key), SAVING)
	end
	-- refused before the screen ever saw the value in force
	local g = New()
	g.p.takes = "held"
	g.Toggle("FixOne")
	g.p.refused.FixOne = { value = 0, why = "No." }
	g.p.revision = g.p.revision + 1
	g.Frames(1, 0.016)
	hasnt("no longer waited for", g.Note("FixOne"), SAVING)
end }

T[#T + 1] = { "on, but not in effect", function()
	local NOT_START, NOT_NOW = "Not in effect until the next start of the game.", "Not in effect at the moment."
	for _, k in ipairs({ { "start", NOT_START, NOT_NOW }, { "itself", NOT_NOW, NOT_START } }) do
		local key, why = "AlphaChild", "The patch cannot [draw] this now."
		local g = New()
		local row, before, states = g.Row(key), g.Note(key), g.p.states
		for _, r in ipairs(g.records) do hasnt(r.key .. ": nothing in the healthy case", g.Note(r.key), "Not in effect") end
		g.Pick(key)
		-- given up while the screen is open: no new revision, only the second number
		g.p.ineffect[key] = { running = 0, ends = k[1], why = why }
		g.p.effect = g.p.effect + 1
		g.Frames(1, 0.016)
		same(k[1] .. ": the state asked once for it", g.p.states, states + 1)
		local note = g.Note(key)
		for _, where in ipairs({ note, S.Text(g.ids.DetailNote) }) do
			has(k[1] .. ": said", where, k[2] .. " In use now: 0 = off")
			has(k[1] .. ": why", where, "The patch cannot (draw) this now.")
			hasnt(k[1] .. ": not the other end", where, k[3])
			hasnt(k[1] .. ": the mark would say otherwise", where, HANDOVER)
			hasnt(k[1] .. ": nor what it waits for", where, "It waits while")
		end
		same(k[1] .. ": the chosen value stays", row.Check.checked, true)
		check(k[1] .. ": not greyed, can be changed", row.row.alpha == 1 and not row.Check.disabled)
		check(k[1] .. ": the row holds it", row.row.h >= row.Note.y + row.Note:GetSizeY(), row.row.h)
		same(k[1] .. ": nothing is written", #g.p.sets, 0)
		hasnt(k[1] .. ": the others say nothing", g.Note("FixOne"), "Not in effect")
		g.Frames(120, 1 / 60)
		same(k[1] .. ": quiet again", g.p.states, states + 1)
		g.Key(ESC)
		g.Button("gamemenu")
		has(k[1] .. ": opened again", g.Note(key), k[2])
		-- the state ends
		g.p.ineffect[key] = nil
		g.p.effect = g.p.effect + 1
		g.Frames(1, 0.016)
		same(k[1] .. ": the sentence goes", g.Note(key), before)
		hasnt(k[1] .. ": on the right too", S.Text(g.ids.DetailNote), "Not in effect")
		-- the player switches it off: the row is an ordinary one
		g.p.ineffect[key] = { running = 0, ends = k[1], why = why }
		g.p.effect = g.p.effect + 1
		g.Frames(1, 0.016)
		g.p.ineffect[key] = nil   -- the patch's side: 0 is in effect
		g.Toggle(key)
		g.Frames(1, 0.016)
		check(k[1] .. ": off", not row.Check.checked and g.Last().value == 0)
		hasnt(k[1] .. ": off: nothing said", g.Note(key), "Not in effect")
	end
	-- an older patch without the table and the number
	local g = New({ before = function(p) p.ineffect = nil; p.effect = nil end })
	same("no such table: as before", g.Row("AlphaChild").row.alpha, 1)
end }

-- ------------------------------------------------------------------------------------------------- numbers and texts

T[#T + 1] = { "a number", function()
	local g = New()
	g.Pick("BetaRange")
	same("empty while the value is outside the range", g.ids.ValueEdit.text, "")
	S.Click(g.Choices()[2].pick)
	same("choosing the range writes nothing", #g.p.sets, 0)
	check("the field is meant", S.focus == g.ids.ValueEdit and string.find(S.Text(g.ids.DetailNote), "click Set", 1, true) ~= nil)
	same("the range is not marked yet", g.Choices()[2].pick.checked, false)
	for _, bad in ipairs({ "", "abc", "1.5", "129", "-1", "-2", "1e2", "7 8", "99999999999" }) do
		g.Type(bad)
		g.Set()
		same("<" .. bad .. "> not asked for", #g.p.sets, 0)
		has("<" .. bad .. "> told", g.Note("BetaRange"), "a whole number from 0 to 128")
		same("<" .. bad .. "> kept", g.ids.ValueEdit.text, bad)
	end
	g.Type(" 12 ")
	g.Frames(30, 0.25)
	same("typing writes nothing", #g.p.sets, 0)
	g.Key(ENTER)
	check("Enter writes nothing and closes nothing", #g.p.sets == 0 and not g.root.hidden)
	g.Set()
	check("Set writes", g.Last().value == 12 and #g.p.sets == 1)
	g.Type("5")
	g.Frames(2, 0.3)
	same("a field in use is left alone", g.ids.ValueEdit.text, "5")
	same("shown", g.Value("BetaRange"), "12")
	check("the range is marked", g.Choices()[2].pick.checked and not g.Choices()[1].pick.checked)
	S.Click(g.Choices()[1].pick)
	same("a single value is set at once", g.Last().value, -1)
	g.Pick("GammaTwoRanges")
	same("starts at the value", g.ids.ValueEdit.text, "60")
	for _, v in ipairs({ 9, 11, 1000 }) do
		g.Type(tostring(v))
		g.Set()
		same("both ranges", g.Last().value, v)
	end
	local sets = #g.p.sets
	g.Type("10")
	g.Set()
	same("10 has its own button", #g.p.sets, sets)
	has("both named", g.Note("GammaTwoRanges"), "1 to 9 or 11 to 1000")
end }

T[#T + 1] = { "a text", function()
	local g = New()
	same("in the list, its brackets readable", g.Value("EpsilonText"), '"(VP) "')
	g.Pick("EpsilonText")
	same("the field has the text as it is", g.ids.ValueEdit.text, "[VP] ")
	g.Type("1234567890123")
	g.Set()
	same("too long: not asked for", #g.p.sets, 0)
	has("too long: told", g.Note("EpsilonText"), "too long")
	g.Type("[my] ")
	g.Set()
	same("sent as typed", g.Last().value, "[my] ")
	g.Frames(1, 0.016)
	same("shown", g.Value("EpsilonText"), '"(my) "')
	g.Type("")
	g.Set()
	g.Frames(1, 0.016)
	same("no text", g.Last().value, "")
	same("no text shown", g.Value("EpsilonText"), "no text")
	S.Click(g.ids.ResetOne)
	check("set back", g.Last().value == "[VP] " and g.ids.ValueEdit.text == "[VP] ")
end }

-- ------------------------------------------------------------------------------------------------- back to the shipped values

T[#T + 1] = { "one option back to its shipped value", function()
	local g = New({ before = function(p) p.values.GammaTwoRanges = 5; p.values.DeltaLoad = 0 end })
	g.Pick("GammaTwoRanges")
	has("the shipped value is named", S.Text(g.ids.DetailWhere), "Shipped value: 60")
	check("clicked", S.Click(g.ids.ResetOne))
	check("the shipped one, not the default", #g.p.sets == 1 and g.Last().key == "GammaTwoRanges" and g.Last().value == 60)
	g.Frames(1, 0.016)
	check("done", g.ids.ResetOne.disabled and g.ids.ValueEdit.text == "60")
	same("the others stay", g.p.values.DeltaLoad, 0)
end }

-- the presets (6111). Made up: one option of each group, one the installer fixes, one no list has
local function PresetsOf(values) return { { id = "one", name = "One [a]", text = "What one is.", values = values }, { id = "two", name = "Two",
	text = "What two is.", values = {} } } end

T[#T + 1] = { "a preset asks first, then sets its options", function()
	for _, network in ipairs({ false, true }) do
		local values, want, free, locked = {}, {}, 0, 0
		local count = { now = 0, load = 0, start = 0 }
		for _, r in ipairs(IN.small) do
			if r.kind == "check" and r.changeable ~= false then
				values[r.key] = 1 - r.shipped
				if network and r.mp ~= "picture" then
					locked = locked + 1
				else
					want[r.key], free = 1 - r.shipped, free + 1
					local k = MARKS[r.group] == NEXT_LOAD and "load" or MARKS[r.group] == NEXT_START and "start" or "now"
					count[k] = count[k] + 1
				end
			end
		end
		local g = New({ network = network, presets = PresetsOf(values) })
		check("two buttons, no third", not g.ids.PresetBar.hidden and not g.ids.Preset1.hidden and not g.ids.Preset2.hidden and g.ids.Preset3.hidden)
		same("its name", S.Text(g.ids.PresetText1), "One (a)")
		S.Click(g.ids.Preset1)
		local text = S.Text(g.ids.ConfirmText)
		check("nothing set yet", not g.ids.Confirm.hidden and #g.p.sets == 0)
		has("what it is", text, "What one is.")
		has("how many", text, "Options it changes: " .. free)
		for k, words in pairs({ now = "In this game: ", load = "next game you start or load: ", start = "next start of the game: " }) do
			if count[k] > 0 then has(k, text, words .. count[k]) else hasnt(k, text, words) end
		end
		if locked > 0 then has("locked", text, "keep their value: " .. locked) else hasnt("locked", text, "Locked") end
		S.Click(g.ids.ConfirmNo)
		check("no: nothing set", g.ids.Confirm.hidden and #g.p.sets == 0)
		S.Click(g.ids.Preset1)
		S.Click(g.ids.ConfirmYes)
		same("yes: only what changes", #g.p.sets, free)
		g.Frames(1, 0.3)
		for _, r in ipairs(IN.small) do
			local v = want[r.key]
			if v == nil then v = r.shipped end
			same(r.key, g.p.values[r.key], v)
		end
		S.Click(g.ids.Preset1)
		if locked == 0 then has("again: nothing to do", S.Text(g.ids.ConfirmText), "already has its value") end
		check("no yes then", not S.Click(g.ids.ConfirmYes))
		g.Key(ESC)
		check("Esc closes the question only", g.ids.Confirm.hidden and not g.root.hidden)
		S.Click(g.ids.ResetAll)
		has("the other question has its own words", S.Text(g.ids.ConfirmYesText), "Set them back")
	end
end }

T[#T + 1] = { "the patch's own presets", function()
	local names = {}
	for n, preset in ipairs(IN.presets) do
		local g = New({ records = IN.real, presets = IN.presets })
		names[n] = S.Text(g.ids["PresetText" .. n])
		S.Click(g.ids["Preset" .. n])
		check(preset.id .. ": asked", not g.ids.Confirm.hidden)
		S.Click(g.ids.ConfirmYes)
		g.Frames(1, 0.3)
		for _, r in ipairs(IN.real) do
			local v = preset.values[r.key]
			if v == nil then v = r.shipped end
			same(preset.id .. " " .. r.key, g.p.values[r.key], v)
			hasnt(preset.id .. " " .. r.key .. ": taken", g.Note(r.key), "Not changed")
		end
		-- from one to the next: the last pick wins whatever was there
		local after = IN.presets[n % #IN.presets + 1]
		S.Click(g.ids["Preset" .. n % #IN.presets + 1])
		S.Click(g.ids.ConfirmYes)
		g.Frames(1, 0.3)
		for key, v in pairs(after.values) do same(preset.id .. " then " .. after.id .. " " .. key, g.p.values[key], v) end
	end
	same("the order", table.concat(names, " | "), "Vern's Recommended | Fixes Only | Low Spec Mode")
end }

T[#T + 1] = { "a patch without presets", function()
	local g = New()
	check("no bar, and the list works", g.ids.PresetBar.hidden and #g.p.sets == 0 and g.p.states > 0)
	g = New({ presets = PresetsOf({}), before = function(p) p.table.GetPresets = function() return nil, "not_ready" end end })
	check("no answer: no bar", g.ids.PresetBar.hidden)
end }

T[#T + 1] = { "all options back", function()
	for _, network in ipairs({ false, true }) do
		local g = New({ network = network, before = function(p)
			p.values.GammaTwoRanges = 5; p.values.DeltaLoad = 0; p.values.FixTwo = 0; p.values.AlphaFixed = 0; p.values.EpsilonText = ""
		end })
		local free = network and 3 or 4
		S.Click(g.ids.ResetAll)
		check("asks first", not g.ids.Confirm.hidden and #g.p.sets == 0)
		has("how many", S.Text(g.ids.ConfirmText), "Set " .. free .. " options back")
		has("the locked ones", S.Text(g.ids.ConfirmText), "Locked options keep")
		S.Click(g.ids.ConfirmNo)
		check("no", g.ids.Confirm.hidden and #g.p.sets == 0 and not g.root.hidden)
		S.Click(g.ids.ResetAll)
		S.Click(g.ids.ConfirmYes)
		check("yes", g.ids.Confirm.hidden and #g.p.sets == free, #g.p.sets)
		g.Frames(1, 0.3)
		for _, r in ipairs(IN.small) do
			local kept = r.changeable == false or network and r.mp ~= "picture"
			if not kept then same(r.key .. ": shipped", g.p.values[r.key], r.shipped) end
			hasnt(r.key .. ": settled", g.Note(r.key), SAVING)
		end
		same("the locked one", g.p.values.AlphaFixed, 0)
		same("the other", g.p.values.FixTwo, network and 0 or 1)
		S.Click(g.ids.ResetAll)
		has("nothing left", S.Text(g.ids.ConfirmText), "has its shipped value")
		check("no yes", not S.Click(g.ids.ConfirmYes))
	end
	local g = New({ before = function(p) p.values.DeltaLoad = 0 end })
	S.Click(g.ids.ResetAll)
	has("one", S.Text(g.ids.ConfirmText), "Set 1 option back")
end }

-- ------------------------------------------------------------------------------------------------- open and close

T[#T + 1] = { "Esc goes back one level", function()
	local g = New({ closed = true })
	g.OpenEscMenu()
	g.OpenOptions()
	check("from the game's Options", g.Button("options") and not g.root.hidden)
	same("over both", table.concat(g.popups, " "), "GameMenu Options ours")
	S.Click(g.ids.ResetAll)
	g.Key(ESC)
	check("the question only", g.ids.Confirm.hidden and not g.root.hidden)
	g.Key(ENTER)
	same("Enter reaches no menu below", table.concat(g.popups, " "), "GameMenu Options ours")
	g.Key(ESC)
	check("our screen only", g.root.hidden and table.concat(g.popups, " ") == "GameMenu Options")
	g.Key(ESC)
	g.Key(ESC)
	same("the player's Esc closes the rest", #g.popups, 0)
	g.OpenEscMenu()
	g.Button("gamemenu")
	S.Click(g.ids.CloseButton)
	same("the close button", table.concat(g.popups, " "), "GameMenu")
	same("a key going up is not ours", g.input(257, ESC, 0), false)
	same("nor another key", g.input(256, 65, 0), false)
end }

T[#T + 1] = { "closed and opened again", function()
	local g = New()
	g.p.takes = "held"
	g.Toggle("FixOne")
	g.p.takes = "no"
	g.Toggle("FixTwo")
	g.Key(ESC)
	check("no work while closed", g.update == nil)
	local states = g.p.states
	g.Button("gamemenu")
	same("the state asked once", g.p.states, states + 1)
	same("the list not again", g.p.lists, 1)
	same("no second rows", #g.ids.ListStack.kids, #IN.small + 4)
	has("a change still open is told at once", g.Note("FixOne"), SLOW)
	hasnt("an old refusal is not", g.Note("FixTwo"), "Not changed")
	g.Key(ESC)
	g.p.Take()
	g.Button("gamemenu")
	check("taken while closed", not g.Row("FixOne").Check.checked and not string.find(g.Note("FixOne"), SLOW, 1, true))
	g.Key(ESC)
	g.p.network = true
	g.Button("gamemenu")
	check("a network game since then", g.Row("FixTwo").Check.disabled)
end }

T[#T + 1] = { "the patch does not answer", function()
	local g = New({ before = function(p) p.silent = true end })
	has("told", S.Text(g.ids.Banner), "does not answer")
	check("nothing can be changed", not g.Toggle("FixOne") and not S.Click(g.ids.ResetAll) and #g.p.sets == 0)
	g.Frames(5, 0.016)
	g.p.silent = false
	g.p.revision = g.p.revision + 1
	g.Frames(1, 0.016)
	hasnt("it answers again", S.Text(g.ids.Banner), "does not answer")
	check("and can be changed", g.Toggle("FixOne"))
	g = New({ records = {} })
	has("no list", S.Text(g.ids.Banner), "does not answer")
	check("no right side", g.ids.DetailBox.hidden and g.update == nil)
	g.Key(ESC)
	check("closes", g.root.hidden)
end }

for _, t in ipairs(T) do
	current = t[1]
	local ok, err = xpcall(t[2], function(e) return tostring(e) .. "\n" .. debug.traceback() end)
	if not ok then check("runs to its end", false, err) end
end
print(string.format("menu_test: %d/%d checks passed in %d tests", passed, passed + failed, #T))
if failed > 0 then error("failed", 0) end
