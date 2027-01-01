local Variation = require("ToyKit.Utilities.IdleVariation")

---@type StateBehavior
local ThreatenAndFlee = {}

local function duration(ctx, name)
    local min = ctx:param(name .. "DurationMin")
    local max = ctx:param(name .. "DurationMax")
    return min + math.random() * (max - min)
end

local function idle(ctx)
    ctx:requestSlot("idle")
end

function ThreatenAndFlee:onEnter(ctx)
    self.mode, self.threatened, self.threat = "waiting", false, nil
    local actions = {}
    if ctx:hasSlot("variationA") then
        actions[#actions + 1] = function(ctx) return ctx:requestSlot("variationA") end
    end
    if ctx:hasSlot("variationB") then
        actions[#actions + 1] = function(ctx) return ctx:requestSlot("variationB") end
    end
    if ctx:hasSlot("variationC") then
        actions[#actions + 1] = function(ctx) return ctx:requestSlot("variationC") end
    end
    if ctx:hasSlot("variationD") then
        actions[#actions + 1] = function(ctx) return ctx:requestSlot("variationD") end
    end
    self.rest = Variation.new(actions, ctx:param("waitMin"), ctx:param("waitMax"),
        ctx:param("selectionMode"), ctx:param("randomFirst") == 1, ctx:param("avoidRepeat") == 1)
    idle(ctx)
end

local function flee(self, ctx)
    Variation.cancel(self.rest, ctx)
    self.mode, self.left = "running", duration(ctx, "flee")
end

function ThreatenAndFlee:onTick(ctx, dt)
    local distance = ctx:distance()
    local stop = ctx:param("stopRange")
    local lost = not distance or distance > ctx:param("loseDistance")

    -- 一撃の途中で距離が変わっても、振り抜いてから逃走に移る。
    if self.threat then
        if ctx:status(self.threat) == "Running" then
            return
        end
        self.threat = nil
        flee(self, ctx)
    end

    if lost or distance >= ctx:param("rearmRange") then
        self.threatened = false
    end
    if lost or (stop > 0 and distance <= stop) then
        self.mode = "waiting"
    elseif not self.threatened and distance <= ctx:param("threatenRange") then
        Variation.cancel(self.rest, ctx)
        ctx:requestSlot("faceTarget")
        local result, handle = ctx:requestSlot("threaten")
        if result == "Started" then
            self.threat, self.threatened = handle, true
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
        ctx:requestSlot("flee")
    elseif self.mode == "waiting" and ctx:hasSlot("patrol") and ctx:trait("hasPatrol") == 1 then
        ctx:requestSlot("patrol")
    else
        if self.mode == "waiting" then
            Variation.tick(self.rest, ctx, dt, idle)
        else
            ctx:requestSlot("idle")
        end
        if distance and not self.rest.handle then
            ctx:requestSlot("faceTarget")
        end
    end
end

return ThreatenAndFlee
