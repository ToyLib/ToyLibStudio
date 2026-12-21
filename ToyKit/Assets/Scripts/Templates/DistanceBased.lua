local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local M = {}

function M:onTick(ctx, dt)
    -- 理想の距離に幅を持たせ、境界付近での前進と後退の繰り返しを防ぎます。
    local goal = ctx:param("desiredDistance")
    local margin = ctx:param("tolerance")
    local band = Distance.band(ctx:distance(), math.max(0, goal - margin), goal + margin)
    if not band then
        ctx:request("ToyKit.Idle")
    elseif band == "inside" then
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    else
        -- 近すぎるときは後退、遠すぎるときは前進します。
        local speed = band == "near" and ctx:param("backSpeed") or ctx:param("forwardSpeed")
        ctx:request("ToyKit.AdjustDistance", {stopDistance = goal, speed = speed})
    end
end

return M
