---@type StateBehavior
local Courier = {}

---@param ctx BehaviorContext
---@param input InputState
function Courier:onInput(ctx, input)
    ctx:request("ToyKit.Move", input)
    if input:pressed("A") then
        ctx:request("ToyKit.Jump")
    end
    if input:pressed("Y") then
        ctx:request("StarRelayGear.Magnet")
    end
end

return Courier
