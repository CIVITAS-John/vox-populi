-- Run as lua_probe with start_paused=1 and at least two turns remaining.
local start = Game.GetGameTurn()
local slice = Game.GetTurnSlice()
local polls = 0
local closeRequested = false
-- Check that startup and controller holds prevent simulation, then close cleanly on turn 1.
function StandalonePoll(gameOver)
    polls = polls + 1
    assert(not closeRequested, 'polled again after UserRequestClose')
    assert(not gameOver, 'game ended before the early close')
    if polls <= 2 then
        assert(Game.GetPausePlayer() ~= -1)
        assert(Game.GetGameTurn() == start and Game.GetTurnSlice() == slice, 'simulation updated while paused')
        if polls == 2 then
            Game.SetPausePlayer(-1)
            return true
        end
    elseif polls <= 4 then
        assert(Game.GetPausePlayer() == -1)
        assert(Game.GetGameTurn() == start and Game.GetTurnSlice() == slice, 'simulation updated while held')
        return true
    elseif Game.GetGameTurn() > start then
        assert(Game.GetGameTurn() == start + 1)
        closeRequested = true
        Events.UserRequestClose()
    end
end
