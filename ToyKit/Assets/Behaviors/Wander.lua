local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local Wander = {}

local function duration(ctx, prefix)
    local low = ctx:param(prefix .. "Min")
    return Random.range(low, ctx:param(prefix .. "Max"))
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
            local x, z = Random.circle(ctx:param("radius"))
            self.goal = {x = x, z = z}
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
