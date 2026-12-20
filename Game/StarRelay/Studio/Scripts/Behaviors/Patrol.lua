---@type StateBehavior
local Patrol = {}

---@param ctx BehaviorContext
function Patrol:onEnter(ctx)
    self.returning = false
    print("Patrol started")
end

---@param ctx BehaviorContext
---@param dt number
function Patrol:onTick(ctx, dt)
    -- 配置位置を基準に往復する。中断後も巡回の起点をずらさない。
    self.returning = ctx:elapsed() >= ctx:param("delay") / 2
    local x = self.returning and 0 or ctx:param("distance")
    ctx:request("ToyKit.WalkToOffset", {x=x, z=0, speed=ctx:param("speed")})
end

return Patrol
