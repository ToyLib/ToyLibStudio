---@type StateBehavior
local ReturnHome = {}

function ReturnHome:onTick(ctx)
    ctx:requestSlot("returnHome")
    -- 帰還を要求した後で判定する。未設定なら通知しない。
    if ctx:offsetDistance() <= ctx:param("arrivalDistance") then
        ctx:emitSignalSlot("arrived")
    end
end

return ReturnHome
