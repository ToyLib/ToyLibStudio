---@type StateBehavior
local Courier = {}

---@param ctx BehaviorContext
---@param input InputState
function Courier:onInput(ctx, input)
    ctx:request("ToyKit.Move", input)
    if input:pressed("Confirm") then
        ctx:request("ToyKit.Jump")
    end
    if input:pressed("North") then
        ctx:request("StarRelay.Magnet")
    end
end

return Courier
