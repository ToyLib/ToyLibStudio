-- Action を開始したときのハンドルを保持し、終了理由に応じて次の行動を選ぶ。
local ActionWait = {}

function ActionWait.poll(ctx, handle)
    if not handle then return false, "Unknown" end
    local status, elapsed, reason = ctx:status(handle)
    return status == "Running" or status == "Suspended", status, elapsed, reason
end

return ActionWait
