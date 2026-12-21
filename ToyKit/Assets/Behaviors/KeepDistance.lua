---@type StateBehavior
local KeepDistance = {}

-- 適正距離に入った時点で移動をやめ、相手を向いたまま待つ。
function KeepDistance:onTick(ctx)
    local distance = ctx:distance()
    local near = ctx:param("minDistance")
    local far = ctx:param("maxDistance")
    if not distance then
        ctx:request("ToyKit.Idle")
    elseif distance < near then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = near, speed = ctx:param("retreatSpeed")})
    elseif distance > far then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = far, speed = ctx:param("approachSpeed")})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    end
end

return KeepDistance
