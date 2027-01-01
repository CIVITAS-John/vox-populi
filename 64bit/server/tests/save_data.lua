-- VP64Server.exe --config server.cfg (set lua_probe to this file; require "save data OK" in Logs/Lua.log).
-- Start on turn 0, save after two turns, then set load_save to that save and turns=4 in a fresh run.
local data = Modding.OpenSaveData()
local key = "VP64 probe's key"
if Game.GetGameTurn() == 0 then
	assert(data.GetValue(key) == nil)
	data.SetValue(key, "first")
	assert(data.GetValue(key) == "first")
	data.SetValue(key, 1.25)
	assert(data.GetValue(key) == 1.25)
	data.SetValue(key, 42)
	data.Query("CREATE TABLE SaveProbe (id INTEGER PRIMARY KEY, name TEXT)")
	data.Query("INSERT INTO SaveProbe VALUES (?, ?)", 1, key)
	assert(not pcall(data.Query, "INSERT INTO SaveProbe VALUES (1, 'duplicate')"))
end
assert(data.GetValue(key) == 42)
local rows = data.Query("SELECT name FROM SaveProbe WHERE id = ?", 1)
assert(rows().name == key and rows() == nil)
assert(DB.Query("SELECT name FROM sqlite_master WHERE name = 'SaveProbe'")() == nil)
-- A missing cache copy must fail instead of being created.
local away = "cache/Civ5SavedGameDatabase.db.probe-away"
assert(os.rename("cache/Civ5SavedGameDatabase.db", away))
local errored = not pcall(data.GetValue, key)
local created = io.open("cache/Civ5SavedGameDatabase.db", "rb")
if created then created:close() end
assert(os.rename(away, "cache/Civ5SavedGameDatabase.db"))
assert(not created, "missing cache database was created")
assert(errored, "missing cache database was read")
print("save data OK", Game.GetGameTurn())
