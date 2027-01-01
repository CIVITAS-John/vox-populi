-- VP64Server.exe --config server.cfg (set lua_probe to this file; check Logs/Lua.log for "current deals OK").
-- Use a new game (target turn above 0; the probe runs at game turn 0) and a save with active trades (target turn above the save's turn).
-- The server can exit successfully even if a probe failed or was skipped. Require the marker both times.
-- A trade can appear twice because the count is per player.
assert(not pcall(UI.GetNumCurrentDeals, -1))
assert(not pcall(UI.GetNumCurrentDeals, GameDefines.MAX_PLAYERS))
assert(not pcall(UI.GetNumCurrentDeals, 1.5))
assert(type(UI.GetNumCurrentDeals(GameDefines.MAX_PLAYERS - 1)) == "number")
assert(not pcall(UI.LoadCurrentDeal, -1, 0))
assert(not pcall(UI.LoadCurrentDeal, GameDefines.MAX_PLAYERS, 0))
assert(not pcall(UI.LoadCurrentDeal, 1.5, 0))
assert(not pcall(UI.LoadCurrentDeal, 0, -1))
local scratch = assert(UI.GetScratchDeal())
assert(scratch:GetNumItems() == 0)
local inspected = 0
local checkedFraction = false
for player = 0, GameDefines.MAX_MAJOR_CIVS - 1 do
	local count = UI.GetNumCurrentDeals(player)
	assert(not pcall(UI.LoadCurrentDeal, player, count))
	if count > 0 and not checkedFraction then
		checkedFraction = true
		assert(not pcall(UI.LoadCurrentDeal, player, 0.5))
	end
	for index = 0, count - 1 do
		UI.LoadCurrentDeal(player, index)
		assert(scratch:GetFromPlayer() == player or scratch:GetToPlayer() == player)
		local items = scratch:GetNumItems()
		assert(items > 0)
		scratch:ResetIterator()
		for _ = 1, items do
			assert(scratch:GetNextItem() ~= nil)
		end
		assert(scratch:GetNextItem() == nil)
		scratch:ClearItems()
		assert(UI.GetScratchDeal():GetNumItems() == 0)
		UI.LoadCurrentDeal(player, index)
		assert(scratch:GetNumItems() == items)
		inspected = inspected + 1
	end
end
if Game.GetGameTurn() == 0 then
	assert(inspected == 0)
else
	assert(inspected > 0, "use a save with active trades")
end
print("current deals OK", inspected)
