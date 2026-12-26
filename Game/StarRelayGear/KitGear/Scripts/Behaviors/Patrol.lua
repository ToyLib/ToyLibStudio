---@type StateBehavior
local Patrol = {}

---@param ctx BehaviorContext
---@param dt number
function Patrol:onTick(ctx, dt)
    -- 配置地点から前半で進み、後半で戻る。中断しても起点は変わらない。
    local outbound = ctx:elapsed() < ctx:param("delay") / 2
    local x = outbound and ctx:param("distance") or 0
    ctx:request("ToyKit.WalkToOffset", {x=x, z=0, speed=ctx:param("speed")})
end

return Patrol
