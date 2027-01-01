---@type StateBehavior
local Patrol = {}

function Patrol:onTick(ctx)
    if ctx:trait("hasPatrol") == 1 then
        ctx:requestSlot("patrol")
    else
        ctx:requestSlot("idle")
    end
end

return Patrol
