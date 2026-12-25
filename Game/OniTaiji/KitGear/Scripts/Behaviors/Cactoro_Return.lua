-- 出現地点に着いたら StateGraph に巡回への復帰を通知する。
---@type StateBehavior
local Return = {}

function Return:onTick(ctx)
    ctx:request("ToyKit.ReturnHome")
    if ctx:offsetDistance() <= 0.1 then
        ctx:emitSignal("Cactoro.Arrived", "Self")
    end
end

return Return
