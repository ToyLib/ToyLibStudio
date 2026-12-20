---@type StateBehavior
local Welcome = {}

---@param ctx BehaviorContext
function Welcome:onEnter(ctx)
    ctx:request("ToyKit.Idle")
    self.duration = 1.5 * ctx:param("watchScale")
end

---@param ctx BehaviorContext
---@param dt number
function Welcome:onTick(ctx, dt)
    if ctx:elapsed() < self.duration then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Welcome
