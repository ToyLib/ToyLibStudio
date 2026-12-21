local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local Timid = {}

function Timid:onEnter()
    self.mode = "idle"
end

-- 一度気づいた相手には、安全距離まで離れるまで再抽選しない。
function Timid:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance or distance >= ctx:param("safeDistance") then
        self.mode = "idle"
    elseif self.mode == "idle" and distance <= ctx:param("noticeDistance") then
        self.mode, self.left = "alert", ctx:param("alertSec")
    end

    if self.mode == "alert" then
        self.left = self.left - dt
        if self.left <= 0 then
            self.mode = Random.chance(ctx:param("fleeChance")) and "flee" or "watch"
        end
    end
    if self.mode == "flee" then
        ctx:request("ToyKit.Flee")
    else
        ctx:request("ToyKit.Idle")
        if self.mode ~= "idle" then
            ctx:request("ToyKit.FaceTarget")
        end
    end
end

return Timid
