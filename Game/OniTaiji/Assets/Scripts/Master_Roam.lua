---@type StateBehavior
local Watch = {}

function Watch:onEnter(ctx)
    ctx:request("ToyKit.Idle")
end

function Watch:onTick(ctx)
    if ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    elseif ctx:canSee() then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Watch
