local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local KeepDistance = {}

-- 適正距離に入った時点で移動をやめ、相手を向いたまま待つ。
function KeepDistance:onTick(ctx)
    local distance = ctx:distance()
    local near = ctx:param("minDistance")
    local far = ctx:param("maxDistance")
    local band = Distance.band(distance, near, far)
    if not band then
        ctx:request("ToyKit.Idle")
    elseif band == "near" then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = near, speed = ctx:param("retreatSpeed")})
    elseif band == "far" then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = far, speed = ctx:param("approachSpeed")})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    end
end

return KeepDistance
