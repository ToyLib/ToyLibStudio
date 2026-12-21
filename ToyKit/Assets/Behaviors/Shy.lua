---@type StateBehavior
local Shy = {}

function Shy:onEnter()
    self.moving = false
end

-- 近すぎれば後ずさりし、離れすぎればついていく。落ち着く距離まで移動を続ける。
function Shy:onTick(ctx)
    local distance = ctx:distance()
    if not distance then
        self.moving = false
        ctx:request("ToyKit.Idle")
        return
    end

    local near = ctx:param("escapeDistance")
    local far = ctx:param("followDistance")
    local comfort = (near + far) / 2
    if distance < near or distance > far then
        self.moving = true
    elseif math.abs(distance - comfort) < 0.001 then
        self.moving = false
    end

    if self.moving then
        local speed = distance < comfort and ctx:param("escapeSpeed") or ctx:param("followSpeed")
        ctx:request("ToyKit.AdjustDistance", {stopDistance = comfort, speed = speed})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    end
end

return Shy
