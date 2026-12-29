-- Run as lua_probe with start_paused=1 and at least two turns remaining.
local start = Game.GetGameTurn()
local polls = 0
-- Check that both startup and controller holds prevent simulation before a clean early exit.
function StandalonePoll(gameOver)
    polls = polls + 1
    if polls <= 3 then
        assert(Game.GetGameTurn() == start and Game.GetPausePlayer() ~= -1)
        if polls == 3 then Game.SetPausePlayer(-1) end
    elseif polls <= 6 then
        assert(Game.GetGameTurn() == start and Game.GetPausePlayer() == -1)
        return true
    elseif gameOver or Game.GetGameTurn() > start then
        Events.UserRequestClose()
    end
end
