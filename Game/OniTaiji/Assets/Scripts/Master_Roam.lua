---@type StateBehavior
local Watch = {}

function Watch:onEnter(ctx)
    ctx:request("ToyKit.Idle")
end

function Watch:onTick(ctx)
    -- 巡回経路があれば巡回を優先する。経路のない配置では待機し、見える相手に向き直る。
    if ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    elseif ctx:canSee() then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Watch
