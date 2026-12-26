-- Master の状態設定に ReceptionistPatrol を選ぶと使われます。delay は 1 往復にかける秒数です。
---@type StateBehavior
local Patrol = {}

---@param ctx BehaviorContext
---@param dt number
function Patrol:onTick(ctx, dt)
    -- 目標は配置地点からの距離で指定します。前半は X 方向に distance だけ進み、後半は 0（出発点）に戻ります。
    local outbound = ctx:elapsed() < ctx:param("delay") / 2
    local x = outbound and ctx:param("distance") or 0
    ctx:request("ToyKit.WalkToOffset", {x=x, z=0, speed=ctx:param("speed")})
end

return Patrol
