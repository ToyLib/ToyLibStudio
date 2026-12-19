---@type StateBehavior
local Guard = {}

function Guard:onTick(ctx)
    ctx:request("ToyKit.Idle")
end

return Guard
