---@type StateBehavior
local Idle = {}

function Idle:onTick(ctx)
    ctx:request("ToyKit.Idle")
end

return Idle
