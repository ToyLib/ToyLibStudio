---@type StateBehavior
local Return = {}

function Return:onTick(ctx)
    ctx:request("ToyKit.ReturnHome")
end

return Return
