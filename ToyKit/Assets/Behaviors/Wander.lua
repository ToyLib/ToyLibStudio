---@type StateBehavior
local Wander = {}

local function duration(ctx, prefix)
    local low = ctx:param(prefix .. "Min")
    return low + math.random() * (ctx:param(prefix .. "Max") - low)
end

function Wander:onEnter(ctx)
    self.goal = nil
    self.left = duration(ctx, "wait")
    ctx:request("ToyKit.Idle")
end

function Wander:onTick(ctx, dt)
    if self.left <= 0 then
        if self.goal then
            self:onEnter(ctx)
        else
            local angle = math.random() * math.pi * 2
            local radius = ctx:param("radius")
            self.goal = {x = radius * math.cos(angle), z = radius * math.sin(angle)}
            self.left = duration(ctx, "walk")
        end
    end
    if self.goal then
        local distance = ctx:offsetDistance(self.goal.x, self.goal.z)
        self.goal.speed = math.max(0.01, distance / math.max(dt, self.left))
        ctx:request("ToyKit.WalkToOffset", self.goal)
    end
    self.left = self.left - dt
end

return Wander
