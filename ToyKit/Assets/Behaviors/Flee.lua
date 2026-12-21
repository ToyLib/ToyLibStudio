---@type StateBehavior
local Flee = {}

function Flee:onEnter()
    self.running = false
end

-- 逃げ始めたら背を向けるので、停止の判断には視界を使わない。
function Flee:onTick(ctx)
    local distance = ctx:distance()
    if not distance or distance >= ctx:param("safeDistance") then
        self.running = false
    elseif distance <= ctx:param("escapeDistance") then
        self.running = true
    end

    if self.running then
        ctx:request("ToyKit.Flee")
    else
        ctx:request("ToyKit.Idle")
    end
end

return Flee
