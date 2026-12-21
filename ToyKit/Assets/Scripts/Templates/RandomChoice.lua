local Random = require("ToyKit.Utilities.Random")
local Cooldown = require("ToyKit.Utilities.Cooldown")

---@type StateBehavior
local M = {}

function M:onEnter(ctx)
    self.choice = Cooldown.new()
end

function M:onTick(ctx, dt)
    Cooldown.update(self.choice, dt)
    if Cooldown.tryStart(self.choice, ctx:param("choiceSec")) then
        -- 次の抽選までは同じ目的地を使います。walkChance は 0〜1 の確率です。
        self.goal = nil
        if Random.chance(ctx:param("walkChance")) then
            local x, z = Random.circle(ctx:param("radius"))
            self.goal = {x = x, z = z, speed = ctx:param("walkSpeed")}
        end
    end

    if self.goal then
        ctx:request("ToyKit.WalkToOffset", self.goal)
    else
        ctx:request("ToyKit.Idle")
    end
end

return M
