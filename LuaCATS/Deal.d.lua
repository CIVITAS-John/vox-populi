--- @meta

--- @class Deal
local Deal = {}

--- Clear the deal's items, stored values and peace terms. On a gameplay scratch deal
--- from `Game.GetScratchDeal()`, this also destroys the native deal and invalidates
--- this handle; call `Game.GetScratchDeal()` again for the next operation.
function Deal:ClearItems() end
