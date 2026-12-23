local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local TimedFlee = {}

function TimedFlee:onEnter()
    self.mode, self.left = "rest", 0
end

function TimedFlee:onTick(ctx, dt)
    local d, stop = ctx:distance(), ctx:param("stopRange")
    if not d or d > ctx:param("loseDistance") or (stop > 0 and d <= stop) then
        self.mode = "rest"
    elseif (self.mode == "rest" and ctx:canSee()) or
           (self.mode == "observe" and self.left <= 0 and d <= ctx:param("resumeFleeDistance")) then
        self.mode = "escape"
        self.left = Random.range(ctx:param("fleeDurationMin"), ctx:param("fleeDurationMax"))
    elseif self.mode == "escape" and self.left <= 0 and ctx:param("fleeDurationMax") > 0 then
        self.mode = "observe"
        self.left = Random.range(ctx:param("observeDurationMin"), ctx:param("observeDurationMax"))
    end
    if self.mode == "escape" then
        ctx:request("ToyKit.Flee")
    else
        ctx:request("ToyKit.Idle")
        if d then ctx:request("ToyKit.FaceTarget") end
    end
    self.left = self.left - dt
end

return TimedFlee
