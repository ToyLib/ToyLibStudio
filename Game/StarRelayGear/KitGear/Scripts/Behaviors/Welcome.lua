---@type StateBehavior
local Welcome = {}

---@param ctx BehaviorContext
function Welcome:onEnter(ctx)
    ctx:request("ToyKit.Idle")
end

---@param ctx BehaviorContext
---@param dt number
function Welcome:onTick(ctx, dt)
    if ctx:elapsed() < ctx:param("duration") then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Welcome
