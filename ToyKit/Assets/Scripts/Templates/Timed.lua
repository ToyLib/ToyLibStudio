local Timer = require("ToyKit.Utilities.Timer")

---@type StateBehavior
local M = {}

function M:onEnter(ctx)
    self.timer = Timer.new(ctx:param("intervalSec"))
end

function M:onTick(ctx, dt)
    ctx:request("ToyKit.Idle")
    if Timer.update(self.timer, dt) then
        -- 指定秒数ごとに一度だけ対象を向きます。ここを定期的に行う処理に置き換えます。
        if ctx:distance() then
            ctx:request("ToyKit.FaceTarget")
        end
        Timer.start(self.timer, ctx:param("intervalSec"))
    end
end

return M
