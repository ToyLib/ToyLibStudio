---@type StateBehavior
local ReturnHome = {}

function ReturnHome:onTick(ctx)
    ctx:request("ToyKit.ReturnHome")
end

return ReturnHome
