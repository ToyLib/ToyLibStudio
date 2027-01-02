-- KitGear/Characters/Toby.json の stateGraph は Courier です。StateGraphs/Courier.json の Field がこの入力処理を使います。
-- ctx は、操作を要求したり状態を調べたりするために ToyKit が渡す引数です。
---@type StateBehavior
local Courier = {}

---@param ctx BehaviorContext
---@param input InputState
function Courier:onInput(ctx, input)
    -- 移動には方向を含む入力を毎回渡します。pressed はボタンを押した瞬間だけ true になります。
    ctx:request("ToyKit.Move", input)
    if input:pressed("Confirm") then
        ctx:request("ToyKit.Jump")
    end
    if input:pressed("North") then
        -- Toby.json の ApplyEffect を通して磁石を要求します。再使用できるかはシーンが判断します。
        ctx:request("StarRelayGear.Magnet")
    end
end

return Courier
