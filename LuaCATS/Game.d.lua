--- @meta

--- @class Game
--- @field [string] function
Game = {}

--- Result is different for each player! Don't use in functions that affect the game state or it will desync!
--- @return PlayerId
function Game.GetActivePlayer() end

--- Result is different for each player! Don't use in functions that affect the game state or it will desync!
--- @return TeamId
function Game.GetActiveTeam() end

--- Return Civ's pregame random seed inputs, not mutable live RNG state.
--- @return { SyncRandSeed: integer, MapRandSeed: integer }
function Game.GetRandomSeeds() end

--- Given an in-game great work ID, return its database row ID
--- @param eGreatWork GreatWorkId
--- @return GreatWorkType eGreatWorkType
function Game.GetGreatWorkType(eGreatWork) end

--- Load screen only, from SequenceGameInitComplete and then each update.
--- Lays out the next batch of map graphics the DLL deferred, once the last
--- one has been dispatched. False when done (or after 10 minutes)
--- @return boolean bPending
function Game.ContinueDeferredLayout() end

--- Load screen only. Progress of the deferred map layout, in estimated KB
--- @return integer iDone
--- @return integer iTotal
function Game.GetDeferredLayoutProgress() end

--- One item in a current deal returned by `Game.GetCurrentDeals`.
--- @class CurrentDealItem
--- @field itemType integer TradeableItems value
--- @field duration integer
--- @field finalTurn integer
--- @field data1 integer
--- @field data2 integer
--- @field data3 integer
--- @field flag1 boolean
--- @field fromPlayerID PlayerId

--- One current deal returned by `Game.GetCurrentDeals`.
--- @class CurrentDeal
--- @field otherPlayerID PlayerId
--- @field items CurrentDealItem[]

--- Acquire the gameplay scratch deal for one operation. It starts with no items,
--- parties or stored deal values. Call `Deal:ClearItems()` when finished: clearing
--- a gameplay scratch deal destroys the native deal and invalidates its handle.
--- @return Deal | nil deal
--- @return string | nil reason
function Game.GetScratchDeal() end

--- A player's current deals copied into plain Lua data, indexed from 1 in native
--- order. A player with no current deals gets an empty table. An invalid player ID
--- (not an integer in `0 .. GameDefines.MAX_CIV_PLAYERS - 1`) returns nil and a reason.
--- @param playerID PlayerId
--- @return CurrentDeal[] | nil deals
--- @return string | nil reason
function Game.GetCurrentDeals(playerID) end
