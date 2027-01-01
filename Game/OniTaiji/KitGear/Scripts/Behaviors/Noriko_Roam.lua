-- 海苔子は普段は気ままに過ごし、プレイヤーに追いつかれたら一度だけ威嚇して逃げる。
---@type StateBehavior
local Avoid = {}

local punchRange = 2.3
local rearmRange = 3.5

local function duration(ctx, name)
    local min = ctx:param(name .. "DurationMin")
    local max = ctx:param(name .. "DurationMax")
    return min + math.random() * (max - min)
end

local Variation = require("ToyKit.Utilities.IdleVariation")
local actions = {
    function(ctx) return ctx:request("OniTaiji.RestSit") end,
    function(ctx) return ctx:request("OniTaiji.RestStretch") end
}

local function idle(ctx)
    ctx:request("ToyKit.Idle")
end

function Avoid:onEnter(ctx)
    self.mode = "waiting"
    self.punched = false
    self.punch = nil
    self.rest = Variation.new(actions, 5, 10, 0, true, true)
    idle(ctx)
end

local function flee(self, ctx)
    Variation.cancel(self.rest, ctx)
    self.mode, self.left = "running", duration(ctx, "flee")
end

function Avoid:onTick(ctx, dt)
    local distance = ctx:distance()
    local stop = ctx:param("stopRange")
    local lost = not distance or distance > ctx:param("loseDistance")

    -- 一撃の途中で距離が変わっても、振り抜いてから逃走に移る。
    if self.punch then
        if ctx:status(self.punch) == "Running" then
            return
        end
        self.punch = nil
        flee(self, ctx)
    end

    if lost or distance >= rearmRange then
        self.punched = false
    end
    if lost or (stop > 0 and distance <= stop) then
        self.mode = "waiting"
    elseif not self.punched and distance <= punchRange then
        Variation.cancel(self.rest, ctx)
        ctx:request("ToyKit.FaceTarget")
        local result, handle = ctx:request("OniTaiji.Threaten")
        if result == "Started" then
            self.punch, self.punched = handle, true
            return
        end
        flee(self, ctx)
    elseif self.mode == "waiting" then
        if ctx:canSee() then
            flee(self, ctx)
        end
    elseif self.left <= 0 then
        if self.mode == "running" then
            self.mode, self.left = "watching", duration(ctx, "observe")
        elseif distance <= ctx:param("resumeFleeDistance") then
            flee(self, ctx)
        end
    end

    if self.mode ~= "waiting" then
        self.left = self.left - dt
    end
    if self.mode == "running" then
        ctx:request("ToyKit.Flee")
    elseif self.mode == "waiting" and ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    else
        if self.mode == "waiting" then
            Variation.tick(self.rest, ctx, dt, idle)
        else
            ctx:request("ToyKit.Idle")
        end
        if distance and not self.rest.handle then
            ctx:request("ToyKit.FaceTarget")
        end
    end
end

return Avoid
