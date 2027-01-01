local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local WatchTarget = {}

-- 指定距離内にいる間だけ相手を向く。範囲外では最後の向きを保つ。
function WatchTarget:onTick(ctx)
    ctx:requestSlot("idle")
    local distance = ctx:distance()
    if Distance.within(distance, ctx:param("noticeDistance")) then
        ctx:requestSlot("faceTarget")
    end
end

return WatchTarget
