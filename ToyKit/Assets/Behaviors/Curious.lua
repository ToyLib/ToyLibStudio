---@type StateBehavior
local Curious = {}

-- 気づく範囲に入った相手だけに近づく。相手から近づかれても後退しない。
function Curious:onTick(ctx)
    local distance = ctx:distance()
    local stop = ctx:param("stopDistance")
    if not distance or distance > ctx:param("noticeDistance") then
        ctx:request("ToyKit.Idle")
    elseif distance > stop then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = stop, speed = ctx:param("approachSpeed")})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    end
end

return Curious
