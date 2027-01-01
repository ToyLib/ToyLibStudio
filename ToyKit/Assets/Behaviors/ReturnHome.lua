---@type StateBehavior
local ReturnHome = {}

function ReturnHome:onTick(ctx)
    ctx:requestSlot("returnHome")
end

return ReturnHome
