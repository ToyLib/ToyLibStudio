local Variation = require("ToyKit.Utilities.IdleVariation")
local IdleVariation = {}

local function idle(ctx)
    ctx:requestSlot("idle")
end

function IdleVariation:onEnter(ctx)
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

function IdleVariation:onTick(ctx, dt)
    Variation.tick(self.rest, ctx, dt, idle)
    if not self.rest.handle and ctx:param("watchTarget") == 1 and ctx:hasSlot("faceTarget") and ctx:distance() then
        ctx:requestSlot("faceTarget")
    end
end

return IdleVariation
