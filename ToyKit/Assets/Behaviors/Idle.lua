---@type StateBehavior
local Idle = {}

function Idle:onTick(ctx)
    ctx:requestSlot("idle")
end

return Idle
