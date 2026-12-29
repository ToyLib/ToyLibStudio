---@type StateBehavior
local Battle = {}

function Battle:onEnter(ctx)
    self.action, self.side, self.wait = nil, 1, 0
    self.step = ctx:param("strafeSec")
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action, self.side = nil, -self.side
        self.step = ctx:param("strafeSec")
        self.wait = ctx:param("attackCooldownSec")
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if distance > 4 then
        ctx:request("ToyKit.Chase")
    elseif self.step > 0 then
        self.step = self.step - dt
        local result = ctx:request("ToyKit.Strafe", {x = self.side})
        if result ~= "Started" then self.side = -self.side end
    elseif self.wait > 0 then
        ctx:request("ToyKit.Observe")
    elseif distance > ctx:param("attackRange") then
        ctx:request("ToyKit.Chase")
    else
        local result, handle
        if distance <= 1.8 and not self.swept then
            result, handle = ctx:request("OniTaiji.SpinSweep")
            self.swept = true
        else
            result, handle = ctx:request("OniTaiji.TripleThrust")
            self.swept = false
        end
        if result == "Started" then self.action = handle end
    end
end

return Battle
