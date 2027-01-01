---@type StateBehavior
local Curious = {}

-- 気づく範囲に入った相手だけに近づく。相手から近づかれても後退しない。
function Curious:onTick(ctx)
    local distance = ctx:distance()
    local stop = ctx:param("stopDistance")
    if not distance or distance > ctx:param("noticeDistance") then
        ctx:requestSlot("idle")
    elseif distance > stop then
        ctx:requestSlot("adjustDistance", {stopDistance = stop, speed = ctx:param("approachSpeed")})
    else
        ctx:requestSlot("idle")
        ctx:requestSlot("faceTarget")
    end
end

return Curious
