---@type StateBehavior
local Patrol = {}

function Patrol:onTick(ctx)
    if ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    else
        ctx:request("ToyKit.Idle")
    end
end

return Patrol
