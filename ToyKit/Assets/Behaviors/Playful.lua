local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local Playful = {}

function Playful:onEnter()
    self.mode = "approach"
end

-- 近づいて回り込み、いったん距離を取る。回り込む向きは旋回の途中では変えない。
function Playful:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then
        self.mode = "approach"
        ctx:request("ToyKit.Idle")
        return
    end
    local near = ctx:param("playDistance")
    local far = near + ctx:param("backOff")
    if self.mode == "approach" and math.abs(distance - near) < 0.01 then
        self.mode, self.left = "circle", ctx:param("circleSec")
        self.side = Random.side()
    elseif self.mode == "circle" and (self.left <= 0 or distance < 0.1 or distance >= far) then
        self.mode = "away"
    end
    if self.mode == "away" and distance >= far - 0.01 then
        self.mode = "approach"
    end
    if self.mode == "circle" then
        ctx:request("ToyKit.Strafe", {x = self.side})
        self.left = self.left - dt
    else
        local goal = self.mode == "away" and far or near
        ctx:request("ToyKit.AdjustDistance", {stopDistance = goal, speed = ctx:param("speed")})
    end
end

return Playful
