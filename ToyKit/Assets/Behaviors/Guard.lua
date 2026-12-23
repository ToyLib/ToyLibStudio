---@type StateBehavior
local Guard = {}

function Guard:onEnter()
    self.mode = "rest"
end

function Guard:onTick(ctx, dt)
    local d, home = ctx:distance(), ctx:offsetDistance()
    local radius, stop = ctx:param("guardRadius"), ctx:param("stopDistance")
    local inside = d and d <= ctx:param("loseDistance") and home <= radius and ctx:targetHomeDistance() <= radius
    if not inside then self.mode = "return" end
    if self.mode == "return" and home < 0.05 then self.mode = "rest" end
    if (self.mode == "rest" and inside and ctx:canSee()) or (self.mode == "pursue" and d <= stop) then
        self.mode, self.left = "alert", ctx:param("alertSec")
    end
    if self.mode == "alert" and self.left <= 0 and d > stop then self.mode = "pursue" end

    if self.mode == "return" then
        ctx:request("ToyKit.WalkToOffset", {x = 0, z = 0, speed = ctx:param("returnSpeed")})
    elseif self.mode == "pursue" then
        ctx:request("ToyKit.RunToTarget", {speed = ctx:param("chaseSpeed"), stopDistance = stop})
    elseif self.mode == "alert" then
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
        self.left = self.left - dt
    else
        ctx:request("ToyKit.Idle")
    end
end

return Guard
