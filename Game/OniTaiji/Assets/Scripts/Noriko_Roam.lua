---@type StateBehavior
local Avoid = {}

local function duration(ctx, name)
    local min = ctx:param(name .. "DurationMin")
    local max = ctx:param(name .. "DurationMax")
    return min + math.random() * (max - min)
end

function Avoid:onEnter(ctx)
    self.mode = "waiting"
    ctx:request("ToyKit.Idle")
end

function Avoid:onTick(ctx, dt)
    local distance = ctx:distance()
    local stop = ctx:param("stopRange")
    if not distance or distance > ctx:param("loseDistance")
        or (stop > 0 and distance <= stop) then
        self.mode = "waiting"
    elseif self.mode == "waiting" and ctx:canSee() then
        self.mode, self.left = "running", duration(ctx, "flee")
    elseif self.mode == "running" and self.left <= 0 then
        self.mode, self.left = "watching", duration(ctx, "observe")
    elseif self.mode == "watching" and self.left <= 0
        and distance <= ctx:param("resumeFleeDistance") then
        self.mode, self.left = "running", duration(ctx, "flee")
    end

    if self.mode ~= "waiting" then self.left = self.left - dt end
    if self.mode == "running" then
        ctx:request("ToyKit.Flee")
    elseif self.mode == "waiting" and ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    else
        ctx:request("ToyKit.Idle")
        if distance then ctx:request("ToyKit.FaceTarget") end
    end
end

return Avoid
