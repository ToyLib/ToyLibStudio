---@type StateBehavior
local Lazy = {}

function Lazy:onEnter(ctx)
    self.goal = nil
    self.left = ctx:param("restSec")
end

-- 休憩ごとに短い散歩の目的地を決める。壁で進めない場合も時間で切り上げる。
function Lazy:onTick(ctx, dt)
    self.left = self.left - dt
    if self.goal then
        if self.left <= 0 or ctx:offsetDistance(self.goal.x, self.goal.z) < 0.05 then
            self:onEnter(ctx)
        end
    elseif self.left <= 0 then
        local angle = math.random() * 2 * math.pi
        local radius = ctx:param("radius")
        self.goal = {x = radius * math.cos(angle), z = radius * math.sin(angle), speed = ctx:param("walkSpeed")}
        self.left = ctx:param("walkSec")
    end
    if self.goal then
        ctx:request("ToyKit.WalkToOffset", self.goal)
    else
        ctx:request("ToyKit.Idle")
    end
end

return Lazy
