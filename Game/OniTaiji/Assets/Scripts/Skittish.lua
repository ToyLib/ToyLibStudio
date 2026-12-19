local Wander = require("Wander")

---@type StateBehavior
local Skittish = {}

local function start(self, mode, duration)
    self.mode, self.timer = mode, duration
end

local function duration(ctx, key)
    local low = ctx:trait("flee." .. key .. "DurationMin")
    local high = ctx:trait("flee." .. key .. "DurationMax")
    return low + math.random() * (high - low)
end

function Skittish:onEnter(ctx)
    self.mode = "roam"
    Wander.onEnter(self, ctx)
end

function Skittish:onTick(ctx, dt)
    local d = ctx:distance()
    local close = d and d <= ctx:trait("flee.stopRange")
    local near = d and d <= ctx:trait("flee.resumeFleeDistance")
    local safe = ctx:param("safeDistance")
    if self.mode == "roam" then
        if not close and ctx:canSee() then
            local chance = ctx:trait("healthRatio") < 1 and 0.95 or 0.70
            if near or math.random() < chance then
                start(self, "run", duration(ctx, "flee"))
            else
                start(self, "alert", 0.5 + math.random() * 0.5)
            end
        end
    elseif self.mode == "return" then
        if d and d <= safe then
            start(self, "watch", duration(ctx, "observe"))
        elseif ctx:offsetDistance() <= 0.1 then
            self:onEnter(ctx)
        end
    elseif not d or d > ctx:trait("flee.loseDistance") then
        start(self, "return", 0)
    elseif close then
        self:onEnter(ctx)
    elseif self.timer <= 0 then
        if self.mode == "run" then
            start(self, "watch", duration(ctx, "observe"))
        elseif near then
            start(self, "run", duration(ctx, "flee"))
        elseif self.mode == "alert" then
            start(self, "watch", duration(ctx, "observe"))
        elseif d > safe then
            start(self, "return", 0)
        end
    end

    if self.mode == "roam" then
        if close then ctx:request("ToyKit.Idle") else Wander.onTick(self, ctx, dt) end
        return
    end
    self.timer = self.timer - dt
    if self.mode == "return" then ctx:request("ToyKit.ReturnHome")
    elseif self.mode == "run" then ctx:request("ToyKit.Flee")
    elseif self.mode == "alert" then ctx:request("ToyKit.Alert")
    else ctx:request("ToyKit.Observe") end
end

return Skittish
