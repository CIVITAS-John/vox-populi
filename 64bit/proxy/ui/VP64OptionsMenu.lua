-- VP64OptionsMenu.lua - the in-game options screen of the Vox Populi 64-bit patch (ticket 5735, epic 5669, D426).
-- The proxy opens it once per game (ContextPtr:LoadNewContext) and hands it the VP64 table through
-- LuaEvents.VP64MenuAttach(VP64, rec). The contract: research/06-tooling-and-workflows/live-options.md section 4.2.
-- Every title, help text, value, section, parent, group and lock comes from VP64.GetList() and VP64.GetState(): no option is
-- named here. The screen changes nothing by itself: it calls VP64.Set and shows a change as taken only when
-- GetState().values gives the value that was asked for.
-- Our own text (D83). SPDX-License-Identifier: GPL-3.0-or-later

local CONTRACT = 1
local MENU_ROW = 40     -- every row of the Esc menu (five 45 px rows fill its box; six of 40 px fit)
local WAIT_S = 3        -- a change not in force after this long gets the waiting text
local POLL_S = 0.25     -- while a change is waited for, the state is asked this often
local LIST_WIDTH = 510
local INDENT = 24       -- one level of the list
local PRESET_BUTTONS = 3   -- the buttons the XML has for presets

local TEXT = {
	banner = "Tick a box, or click an option with an arrow and choose its value on the right. A change is saved at once.",
	banner_network = "Network or hot seat game: some options are locked.",
	no_answer = "The patch does not answer, so nothing can be changed here now. The options file still works.",
	file = "Options file: ",
	close = "Close",
	after_pause = "Takes effect in this game after a short pause.",
	after_handover = "Takes effect in this game, usually within half a minute.",
	next_load = "Takes effect from the next game you start or load.",
	next_start = "Takes effect from the next start of the game.",
	still_uses = "This game still uses: ",
	still_uses_old = "This game still uses the value from before.",
	not_this_start = "Not in effect until the next start of the game.",
	not_now = "Not in effect at the moment.",
	in_use = "In use now: ",
	saving = "Saving the change...",
	slow = "Saved. The game takes the change as soon as it goes on.",
	refused = "Not changed: ",
	game_refused = "The game refused the change to: ",
	report = "Report file: ",
	refused_plain = "the patch did not take the change. Please try again.",
	other_value = "the options file has got another value meanwhile.",
	fixed = "The installer sets this. It cannot be changed here.",
	locked = "Locked in a network or hot seat game.",
	off_by = "No effect now, because this is off: ",
	where = "%s, in section %s of the options file\nShipped value: %s",
	number = "A whole number from %s:",
	number_bad = "type a whole number from %s.",
	number_hint = "Type the number below, then click Set.",
	text_edit = "The text (at most %d characters):",
	text_long = "the text is too long.",
	empty_text = "no text",
	reset_one = "Back to the shipped value",
	reset_is = "Has the shipped value",
	reset_all = "All options back to the shipped values",
	confirm = "Set %d options back to the values the patch was shipped with?",
	confirm_one = "Set 1 option back to the value the patch was shipped with?",
	confirm_locked = "Locked options keep their value.",
	confirm_none = "Every option that can be changed here has its shipped value.",
	yes = "Set them back",
	presets = "Presets:",
	preset_yes = "Use this preset",
	preset_none = "Every option that it sets already has its value.",
	preset_count = "Options it changes: ",
	preset_now = "In this game: ",
	preset_pause = "The picture can stand still for a few seconds while they change.",
	preset_load = "From the next game you start or load: ",
	preset_start = "From the next start of the game: ",
	preset_locked = "Locked now, they keep their value: ",
	preset_keeps = "Your own values of these options are replaced.",
	no = "Cancel",
	ok = "OK",
}

-- What the right side says after the mark, by the group; the list has the mark alone. B: how long the picture stands still (the
-- terrain made again; measured at 1.9 to 3.1 s, live-options.md 5.6). C has no such sentence: ticket 5801 took its standstill away.
local MORE = {
	B = "It can stop the picture for up to three seconds.",
	C = "It waits while a planned path, an attack arc or a fight is shown.",
}

-- the mark of an option that does not act at once, by its group; a group this file does not know gets the latest one
local MARK = { A = false, B = TEXT.after_pause, C = TEXT.after_handover, D = TEXT.next_load, E = TEXT.next_start }

local vp64                  -- the proxy's table
local attached = {}         -- gamemenu, options: the built button instances
local list, byKey           -- the records
local rows = {}             -- key -> { c = controls, h = height, note = text }
local choiceRows = {}       -- the pool of value rows on the right
local state                 -- the last good GetState()
local revision              -- the revision the state was asked at
local effect                -- and GetRevision's second number: options that went out of effect, or came back
local pending = {}          -- key -> { want, was, rev, t, slow }
local said = {}             -- key -> why a change was not made, until the next try or the screen's end
local selected              -- key of the chosen option
local hintRange = false     -- the range's button was clicked: the number field is meant
local confirmChanges        -- the changes the open question is about: { rec, value } each
local quiet = false         -- our own SetCheck is not a click
local sincePoll = 0
local Pick                  -- a value's button on the right (below)

-- ------------------------------------------------------------------------------------------------- texts

-- The interface reads square brackets as markup, so the options' own ones become round; line breaks become its tag.
local function Plain(s)
	s = tostring(s or "")
	s = string.gsub(s, "%[", "(")
	s = string.gsub(s, "%]", ")")
	s = string.gsub(s, "\r", "")
	s = string.gsub(s, "\n", "[NEWLINE]")
	return s
end

local function Warn(s) return "[COLOR_WARNING_TEXT]" .. s .. "[ENDCOLOR]" end
local function Bad(s) return "[COLOR_NEGATIVE_TEXT]" .. s .. "[ENDCOLOR]" end

-- the choice a value belongs to, or nil
local function ChoiceOf(rec, value)
	if type(value) ~= "number" then return nil end
	for _, c in ipairs(rec.choices or {}) do
		if value >= c.from and value <= c.to then return c end
	end
	return nil
end

-- a value in words, for the notes
local function Caption(rec, value)
	if rec.kind == "text" then
		if value == "" then return TEXT.empty_text end
		return Plain('"' .. tostring(value) .. '"')
	end
	local c = ChoiceOf(rec, value)
	if c and c.from == c.to and c.text then return Plain(c.text) end
	return tostring(value)
end

local function Title(key)
	local rec = byKey and byKey[key]
	return Plain(rec and rec.title or key)
end

-- the whole-number ranges of an option, in words ("0 to 128"), or nil
local function Ranges(rec)
	local parts = {}
	for _, c in ipairs(rec.choices or {}) do
		if c.from < c.to then parts[#parts + 1] = string.format("%d to %d", c.from, c.to) end
	end
	if #parts == 0 then return nil end
	return table.concat(parts, " or ")
end

-- ------------------------------------------------------------------------------------------------- the state

-- nil: the option can be changed; else "fixed" or "network"
local function Lock(rec)
	if rec.changeable == false then return "fixed" end
	if state and state.network and rec.mp ~= "picture" then return "network" end
	return nil
end

local function CanChange(rec)
	return state ~= nil and Lock(rec) == nil
end

local function Value(rec)
	return state and state.values[rec.key]
end

local function ReadRevision()
	local ok, rev, mark = pcall(vp64.GetRevision)
	if ok and rev ~= nil then return rev, mark end
	return nil
end

-- Asks the state and settles the changes that are waited for. A failed question leaves no state: nothing can be changed.
local function ReadState()
	sincePoll = 0
	local ok, s = pcall(vp64.GetState)
	if not ok or type(s) ~= "table" or type(s.values) ~= "table" then
		state = nil
		return
	end
	s.off, s.waits, s.running, s.refused = s.off or {}, s.waits or {}, s.running or {}, s.refused or {}
	s.ineffect = s.ineffect or {}
	state = s
	for key, p in pairs(pending) do
		local v, no = s.values[key], s.refused[key]
		if v == p.want or no and no.value == p.want then   -- taken, or taken and refused by the game before we looked
			pending[key] = nil
		elseif v ~= p.was and s.revision ~= p.rev then
			pending[key] = nil
			said[key] = TEXT.other_value
		end
	end
end

-- what stands under an option's title, the most urgent first
local function Notes(rec, withValue)
	local out = {}
	local key = rec.key
	local no = state and state.refused[key]   -- the running game refused this value after the file had it
	if no then
		out[#out + 1] = Bad(TEXT.game_refused .. Caption(rec, no.value))
		if no.why and no.why ~= "" then out[#out + 1] = Bad(Plain(no.why)) end
		if no.report then out[#out + 1] = TEXT.report .. Plain(no.report) end
	end
	if said[key] and not (no and said[key] == Plain(no.why)) then out[#out + 1] = Bad(TEXT.refused .. said[key]) end
	if pending[key] then out[#out + 1] = Warn(pending[key].slow and TEXT.slow or TEXT.saving) end
	local lock = Lock(rec)
	if lock == "fixed" then out[#out + 1] = TEXT.fixed elseif lock == "network" then out[#out + 1] = TEXT.locked end
	local off = state and state.off[key]
	if off then out[#out + 1] = TEXT.off_by .. Title(off.by) end
	local idle = state and state.ineffect[key]   -- the value is kept, and the game does not use it: in place of the marks
	if idle then
		out[#out + 1] = Warn((idle.ends == "itself" and TEXT.not_now or TEXT.not_this_start) .. " " .. TEXT.in_use .. Caption(rec, idle.running))
		out[#out + 1] = Plain(idle.why)
		return table.concat(out, "[NEWLINE]")
	end
	local mark = MARK[rec.group]
	if mark == nil then mark = TEXT.next_start end
	if mark then out[#out + 1] = mark end
	if not withValue and MORE[rec.group] then out[#out + 1] = MORE[rec.group] end
	if state and state.waits[key] then
		local run = state.running[key]
		out[#out + 1] = run ~= nil and TEXT.still_uses .. Caption(rec, run) or TEXT.still_uses_old
	end
	return table.concat(out, "[NEWLINE]")
end

-- ------------------------------------------------------------------------------------------------- drawing

local function SetCheck(control, on)
	quiet = true
	control:SetCheck(on)
	quiet = false
end

local function LayoutList()
	Controls.ListStack:CalculateSize()
	Controls.ListStack:ReprocessAnchoring()
	Controls.ListScroll:CalculateInternalSize()
end

local function LayoutDetail()
	Controls.ChoiceStack:CalculateSize()
	Controls.DetailStack:CalculateSize()
	Controls.DetailStack:ReprocessAnchoring()
	Controls.DetailScroll:CalculateInternalSize()
end

-- One row from the state. Returns true when its height changed.
local function DrawRow(rec)
	local row = rows[rec.key]
	local c = row.c
	if rec.kind == "check" then
		SetCheck(c.Check, (Value(rec) or 0) ~= 0)
		c.Check:SetDisabled(not CanChange(rec))
	end
	local dim = state == nil or state.off[rec.key] ~= nil or Lock(rec) ~= nil
	c.Row:SetAlpha(dim and 0.55 or 1)
	c.Chosen:SetHide(selected ~= rec.key)
	if row.top > 30 then c.FieldText:SetText(state and Caption(rec, Value(rec)) or "") end
	local note = Notes(rec, true)
	if note == row.note then return false end
	row.note = note
	c.Note:SetText(note)
	c.Note:SetHide(note == "")
	local h = row.top + 4
	if note ~= "" then h = row.top + c.Note:GetSizeY() + 6 end
	if h == row.h then return false end
	row.h = h
	c.Row:SetSizeVal(LIST_WIDTH, h)
	c.Chosen:SetSizeVal(LIST_WIDTH, h)
	return true
end

-- The number or text field starts at the value; for a value outside the ranges at the shipped one or the default, else empty.
local function FillField(rec, value)
	if rec.kind == "text" then
		Controls.ValueEdit:SetText(value or "")
		return
	end
	for _, v in ipairs({ value or false, rec.shipped or false, rec.default or false }) do
		local c = v and ChoiceOf(rec, v)
		if c and c.from < c.to then
			Controls.ValueEdit:SetText(tostring(v))
			return
		end
	end
	Controls.ValueEdit:SetText("")
end

-- The right side from the chosen option and the state. fresh: another option was chosen, so the number or text field starts
-- at its value; otherwise the field keeps what the player is typing.
local function DrawDetail(fresh)
	local rec = byKey and byKey[selected]
	Controls.DetailBox:SetHide(rec == nil)
	if not rec then return end
	local value, can = Value(rec), CanChange(rec)
	local ranges = Ranges(rec)
	Controls.DetailTitle:SetText(Plain(rec.title))
	Controls.DetailWhere:SetText(Plain(string.format(TEXT.where, rec.key, rec.section, Caption(rec, rec.shipped))))
	Controls.DetailHelp:SetText(Plain(rec.help))

	local n = 0
	for _, c in ipairs(rec.choices or {}) do
		n = n + 1
		local r = choiceRows[n]
		if not r then
			r = {}
			ContextPtr:BuildInstanceForControl("VP64ChoiceRow", r, Controls.ChoiceStack)
			choiceRows[n] = r
		end
		local number = c.from == c.to and tostring(c.from) or string.format("%d to %d", c.from, c.to)
		r.Text:SetText(Plain(number .. " = " .. tostring(c.full or c.text or "")))
		SetCheck(r.Pick, ChoiceOf(rec, value) == c)
		r.Pick:SetDisabled(not can)
		r.Root:SetSizeY(math.max(34, r.Text:GetSizeY() + 12))
		r.Root:SetHide(false)
		r.Pick:RegisterCheckHandler(function() if not quiet then Pick(rec, c) end end)
	end
	for i = n + 1, #choiceRows do choiceRows[i].Root:SetHide(true) end

	local edit = ranges ~= nil or rec.kind == "text"
	Controls.EditRow:SetHide(not edit or not can)   -- a field that cannot be used is not shown: it has no disabled state
	if edit then
		Controls.EditHint:SetText(ranges and string.format(TEXT.number, ranges) or string.format(TEXT.text_edit, rec.maxbytes or 64))
		if fresh then FillField(rec, value) end
	end

	local note = Notes(rec, false)
	if hintRange then note = TEXT.number_hint .. (note ~= "" and "[NEWLINE]" .. note or "") end
	Controls.DetailNote:SetText(note)
	Controls.DetailNote:SetHide(note == "")

	local same = value == rec.shipped
	Controls.ResetOneText:SetText(same and TEXT.reset_is or TEXT.reset_one)
	Controls.ResetOne:SetDisabled(same or not can)
	LayoutDetail()
end

local function DrawAll()
	if not list then return end
	if not state then
		Controls.Banner:SetText(Warn(TEXT.no_answer))
	else
		Controls.Banner:SetText(state.network and Warn(TEXT.banner_network) or TEXT.banner)
	end
	Controls.ResetAll:SetDisabled(state == nil)
	for n = 1, PRESET_BUTTONS do Controls["Preset" .. n]:SetDisabled(state == nil) end
	local moved = false
	for _, rec in ipairs(list) do
		if DrawRow(rec) then moved = true end
	end
	if moved then LayoutList() end
	DrawDetail(false)
end

-- ------------------------------------------------------------------------------------------------- changing

local function Select(key)
	if selected ~= key then
		selected = key
		hintRange = false
		local moved = false
		for _, rec in ipairs(list) do
			if DrawRow(rec) then moved = true end
		end
		if moved then LayoutList() end
		DrawDetail(true)
		Controls.DetailScroll:SetScrollValue(0)
	end
end

-- asks the patch for one value; the row tells what came of it
local function Ask(rec, value)
	said[rec.key] = nil
	hintRange = false
	if not CanChange(rec) then return end
	local ok, done, why = pcall(vp64.Set, rec.key, value)
	if ok and done == true then
		pending[rec.key] = { want = value, was = Value(rec), rev = state.revision, t = 0, slow = false }
	elseif ok and done == false and type(why) == "string" and why ~= "" then
		said[rec.key] = Plain(why)
	else
		said[rec.key] = TEXT.refused_plain
	end
end

-- a value's button on the right. A range has no value of its own: the number field gives it.
Pick = function(rec, choice)
	if choice.from == choice.to then
		Ask(rec, choice.from)
	else
		said[rec.key] = nil
		hintRange = true
		Controls.ValueEdit:TakeFocus()
	end
	DrawAll()
end

-- the list's box: 0 and 1 change places
local function Toggle(rec)
	Select(rec.key)
	Ask(rec, (Value(rec) or 0) ~= 0 and 0 or 1)
	DrawAll()
end

-- The field's value is written by the Set button only: the game also reports a field as entered when it loses the focus.
local function SetFromField()
	local rec = byKey and byKey[selected]
	if not rec or not CanChange(rec) then return end
	local typed = Controls.ValueEdit:GetText() or ""
	if rec.kind == "text" then
		if #typed > (rec.maxbytes or 64) then
			said[rec.key] = TEXT.text_long
		else
			Ask(rec, typed)
		end
	else
		local v = tonumber(string.match(typed, "^%s*(%-?%d+)%s*$"))
		local c = v and ChoiceOf(rec, v)
		if c and c.from < c.to then
			Ask(rec, v)
		else
			said[rec.key] = string.format(TEXT.number_bad, Ranges(rec) or "")
		end
	end
	DrawAll()
end

local function CloseConfirm()
	confirmChanges = nil
	Controls.Confirm:SetHide(true)
end

-- What stands between the options now and the wanted values: the changes that can be made, and how many are locked. wanted gives an
-- option's value, nil = left alone.
local function Changes(wanted)
	local changes, locked = {}, 0
	for _, rec in ipairs(list) do
		local v = wanted(rec)
		if v ~= nil and Value(rec) ~= v then
			if CanChange(rec) then changes[#changes + 1] = { rec = rec, value = v } else locked = locked + 1 end
		end
	end
	return changes, locked
end

local function OpenConfirm(changes, text, yes)
	confirmChanges = changes
	Controls.ConfirmText:SetText(text)
	Controls.ConfirmYesText:SetText(yes)
	Controls.ConfirmYes:SetHide(#changes == 0)
	Controls.ConfirmNoText:SetText(#changes == 0 and TEXT.ok or TEXT.no)
	Controls.ConfirmFrame:SetSizeVal(520, math.max(240, Controls.ConfirmText:GetSizeY() + 178))   -- 62 over the text, 116 for the buttons
	Controls.ConfirmFrame:ReprocessAnchoring()
	Controls.Confirm:SetHide(false)
end

local function AskResetAll()
	if not state then return end
	local changes, locked = Changes(function(rec) return rec.shipped end)
	local n = #changes
	local text = n == 0 and TEXT.confirm_none or n == 1 and TEXT.confirm_one or string.format(TEXT.confirm, n)
	if locked > 0 then text = text .. "[NEWLINE]" .. TEXT.confirm_locked end
	OpenConfirm(changes, text, TEXT.yes)
end

-- A preset's button: what it is, and before anything is changed how much acts now, at the next load and at the next start (6111).
local function AskPreset(preset)
	if not state then return end
	local changes, locked = Changes(function(rec) return preset.values[rec.key] end)
	local now, load, start, pause = 0, 0, 0, false
	for _, c in ipairs(changes) do
		local group = c.rec.group
		if group == "D" then
			load = load + 1
		elseif group == "A" or group == "B" or group == "C" then
			now = now + 1
			pause = pause or group ~= "A"
		else
			start = start + 1
		end
	end
	local out = { Plain(preset.name), Plain(preset.text), "" }
	if #changes == 0 then
		out[#out + 1] = TEXT.preset_none
	else
		out[#out + 1] = TEXT.preset_count .. #changes
		if now > 0 then out[#out + 1] = TEXT.preset_now .. now end
		if load > 0 then out[#out + 1] = Warn(TEXT.preset_load .. load) end
		if start > 0 then out[#out + 1] = Warn(TEXT.preset_start .. start) end
		out[#out + 1] = TEXT.preset_keeps
		if pause then out[#out + 1] = TEXT.preset_pause end
	end
	if locked > 0 then out[#out + 1] = TEXT.preset_locked .. locked end
	OpenConfirm(changes, table.concat(out, "[NEWLINE]"), TEXT.preset_yes)
end

local function ConfirmYes()
	local changes = confirmChanges or {}
	CloseConfirm()
	for _, c in ipairs(changes) do
		Ask(c.rec, c.value)
		if c.rec.key == selected then FillField(c.rec, c.value) end
	end
	DrawAll()
end

-- ------------------------------------------------------------------------------------------------- open and close

-- The presets' buttons, in the patch's order. A patch without presets (GetPresets came later than contract 1) shows none.
local function BuildPresets()
	local ok, got = false, nil
	if vp64.GetPresets then ok, got = pcall(vp64.GetPresets) end
	if not ok or type(got) ~= "table" then got = {} end
	Controls.PresetBar:SetHide(#got == 0)
	for n = 1, PRESET_BUTTONS do
		local preset, button = got[n], Controls["Preset" .. n]
		button:SetHide(preset == nil)
		if preset then
			Controls["PresetText" .. n]:SetText(Plain(preset.name))
			button:RegisterCallback(Mouse.eLClick, function() AskPreset(preset) end)
		end
	end
end

-- The rows, once: the records do not change while the process runs.
local function BuildList()
	if list then return true end
	local ok, got = pcall(vp64.GetList)
	if not ok or type(got) ~= "table" or #got == 0 then return false end
	byKey = {}
	for _, rec in ipairs(got) do byKey[rec.key] = rec end
	local section
	for _, rec in ipairs(got) do
		if rec.section ~= section then
			section = rec.section
			local s = {}
			ContextPtr:BuildInstanceForControl("VP64SectionRow", s, Controls.ListStack)
			s.Name:SetText(Plain(section))
		end
		local c = {}
		ContextPtr:BuildInstanceForControl("VP64OptionRow", c, Controls.ListStack)
		local x = 8 + INDENT * (rec.depth or 0)
		local isSwitch = rec.category == "switch"
		c.Check:SetOffsetVal(x, 2)
		c.Check:SetHide(rec.kind ~= "check")
		c.Title:SetOffsetVal(x + 40, 8)
		c.Head:SetOffsetVal(x + 40, 6)
		local field = rec.kind ~= "check"   -- its value in a field with an arrow: it is chosen on the right (6111)
		local top = field and 66 or 30   -- where the notes begin
		c.Note:SetOffsetVal(x + 40, top)
		c.Field:SetOffsetVal(x + 40, 32)
		c.Field:SetHide(not field)
		c.Field:RegisterCallback(Mouse.eLClick, function() Select(rec.key) end)
		c.Title:SetText(Plain(rec.title))
		c.Head:SetText(Plain(rec.title))
		c.Title:SetHide(isSwitch)
		c.Head:SetHide(not isSwitch)
		c.Row:RegisterCallback(Mouse.eLClick, function() Select(rec.key) end)
		c.Check:RegisterCheckHandler(function() if not quiet then Toggle(rec) end end)
		rows[rec.key] = { c = c, h = 34, note = false, top = top }
	end
	list = got
	LayoutList()
	BuildPresets()
	return true
end

-- Every frame while the screen is open: the revision (with its second number) is asked once, the state only when it can
-- have changed.
local function OnUpdate(dt)
	if not list then return end
	dt = type(dt) == "number" and dt or 0
	sincePoll = sincePoll + dt
	local rev, mark = ReadRevision()
	local draw = false
	if rev ~= nil and (rev ~= revision or mark ~= effect) or next(pending) ~= nil and sincePoll >= POLL_S then
		revision, effect = rev, mark
		ReadState()
		draw = true
	end
	for _, p in pairs(pending) do
		p.t = p.t + dt
		if p.t >= WAIT_S and not p.slow then
			p.slow = true
			draw = true
		end
	end
	if draw then DrawAll() end
end

local function OnOpen()
	said = {}
	hintRange = false
	CloseConfirm()
	if not vp64 or not BuildList() then
		Controls.Banner:SetText(Warn(TEXT.no_answer))
		Controls.DetailBox:SetHide(true)
		Controls.PresetBar:SetHide(true)
		Controls.ResetAll:SetDisabled(true)
		return
	end
	revision, effect = ReadRevision()
	ReadState()
	if not selected then Select(list[1].key) else DrawDetail(true) end
	DrawAll()
	ContextPtr:SetUpdate(OnUpdate)
end

-- a change still waited for when the screen closes has been waited for long enough when it opens again
local function OnClose()
	ContextPtr:ClearUpdate()
	CloseConfirm()
	for _, p in pairs(pending) do p.slow = true end
end

local function Show() UIManager:QueuePopup(ContextPtr, PopupPriority.InGameUtmost) end
local function Close() UIManager:DequeuePopup(ContextPtr) end

-- ------------------------------------------------------------------------------------------------- the two buttons

-- Our entry stands under "Options". A stack shows its children in the order they came, and ours comes last, so the entries that
-- belong below it are taken out and put in again behind it (6111). One that is hidden keeps its place for when it is shown; one that
-- this menu does not have is passed over, and ours is then the last.
-- Room for one more row in the Esc menu: every row 40 px, "Exit to main menu" 5 px lower (5666, seen live).
local MENU = "/InGame/GameMenu/"
local MENU_ROWS = { "RestartGameButton", "QuickSaveButton", "SaveGameButton", "LoadGameButton", "OptionsButton", "RetireButton",
	"MainMenuButton", "ExitGameButton" }
local MENU_BELOW = { "RetireButton" }   -- the stack's entries under "Options", in their order

local function AttachGameMenu()
	local stack = ContextPtr:LookUpControl(MENU .. "MainStack")
	if not stack then return false end
	local t = {}
	ContextPtr:BuildInstanceForControl("VP64GameMenuEntry", t, stack)
	attached.gamemenu = t
	t.Button:SetSizeVal(320, MENU_ROW)
	t.Button:RegisterCallback(Mouse.eLClick, Show)
	for _, id in ipairs(MENU_BELOW) do
		local c = ContextPtr:LookUpControl(MENU .. id)
		if c then c:ChangeParent(stack) end
	end
	for _, id in ipairs(MENU_ROWS) do
		local c = ContextPtr:LookUpControl(MENU .. id)
		if c then c:SetSizeVal(320, MENU_ROW) end
	end
	local exit = ContextPtr:LookUpControl(MENU .. "MainMenuButton")
	if exit then exit:SetOffsetVal(0, 10) end
	stack:CalculateSize()
	stack:ReprocessAnchoring()
	local box = ContextPtr:LookUpControl(MENU .. "MainContainer")
	if box then box:ReprocessAnchoring() end
	return true
end

local function AttachOptions()
	local parent = ContextPtr:LookUpControl(MENU .. "OptionsMenu_InGame")
	if not parent then return false end
	local t = {}
	ContextPtr:BuildInstanceForControl("VP64OptionsEntry", t, parent)
	attached.options = t
	t.Button:RegisterCallback(Mouse.eLClick, Show)
	return true
end

-- LuaEvents.VP64MenuAttach: may be raised again; only what is missing is attached.
local function OnAttach(table64, rec)
	rec = type(rec) == "table" and rec or {}
	rec.ok, rec.retry, rec.err = false, false, nil
	if type(table64) ~= "table" or table64.Contract ~= CONTRACT then
		rec.err = "the screen needs contract " .. CONTRACT .. ", the table has " ..
			tostring(type(table64) == "table" and table64.Contract or nil)
		return
	end
	vp64 = table64
	Controls.FileLine:SetText(Plain(TEXT.file .. tostring(vp64.File or "")))
	for name, attach in pairs({ gamemenu = AttachGameMenu, options = AttachOptions }) do
		if not attached[name] then
			local ok, res = pcall(attach)
			if not ok then
				rec.err = (rec.err and rec.err .. "; " or "") .. name .. ": " .. tostring(res)
			elseif not res then
				rec.retry = true
			end
		end
		rec[name] = attached[name] ~= nil
	end
	rec.ok = rec.gamemenu and rec.options and rec.err == nil
end

-- ------------------------------------------------------------------------------------------------- at load

ContextPtr:SetHide(true)   -- a context made by LoadNewContext starts visible

ContextPtr:SetShowHideHandler(function(isHide, isInit)
	if isInit then return end
	if isHide then OnClose() else OnOpen() end
end)

-- Esc goes back one level: the open question, then this screen; the menus below close by the player's next Esc.
-- Enter does nothing here, and does not reach the menus below.
ContextPtr:SetInputHandler(function(uiMsg, wParam)
	if uiMsg ~= KeyEvents.KeyDown then return false end
	if wParam == Keys.VK_ESCAPE then
		if confirmChanges then CloseConfirm() else Close() end
		return true
	end
	return wParam == Keys.VK_RETURN
end)

Controls.CloseText:SetText(TEXT.close)
Controls.ResetAllText:SetText(TEXT.reset_all)
Controls.PresetsLabel:SetText(TEXT.presets)
Controls.CloseButton:RegisterCallback(Mouse.eLClick, Close)
Controls.EditSet:RegisterCallback(Mouse.eLClick, SetFromField)
Controls.ResetOne:RegisterCallback(Mouse.eLClick, function()
	local rec = byKey and byKey[selected]
	if not rec then return end
	Ask(rec, rec.shipped)
	FillField(rec, rec.shipped)
	DrawAll()
end)
Controls.ResetAll:RegisterCallback(Mouse.eLClick, AskResetAll)
Controls.ConfirmYes:RegisterCallback(Mouse.eLClick, ConfirmYes)
Controls.ConfirmNo:RegisterCallback(Mouse.eLClick, CloseConfirm)

LuaEvents.VP64MenuAttach.Add(OnAttach)
