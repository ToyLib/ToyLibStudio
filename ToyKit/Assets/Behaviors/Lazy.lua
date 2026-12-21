local Timer = require("ToyKit.Utilities.Timer")
local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local Lazy = {}

function Lazy:onEnter(ctx)
    self.goal = nil
    self.timer = Timer.new(ctx:param("restSec"))
end

-- 休憩ごとに短い散歩の目的地を決める。壁で進めない場合も時間で切り上げる。
function Lazy:onTick(ctx, dt)
    Timer.update(self.timer, dt)
    if self.goal then
        if Timer.ready(self.timer) or ctx:offsetDistance(self.goal.x, self.goal.z) < 0.05 then
            self:onEnter(ctx)
        end
    elseif Timer.ready(self.timer) then
        local x, z = Random.circle(ctx:param("radius"))
        self.goal = {x = x, z = z, speed = ctx:param("walkSpeed")}
        Timer.start(self.timer, ctx:param("walkSec"))
    end
    if self.goal then
        ctx:request("ToyKit.WalkToOffset", self.goal)
    else
        ctx:request("ToyKit.Idle")
    end
end

return Lazy
