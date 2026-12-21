local Timer = require("ToyKit.Utilities.Timer")

-- 再使用を待つ間も毎フレーム update する。待機中の tryStart は残り時間を変更しない。
local Cooldown = {
    new = Timer.new,
    start = Timer.start,
    update = Timer.update,
    ready = Timer.ready
}

function Cooldown.tryStart(timer, seconds)
    if not Timer.ready(timer) then
        return false
    end
    Timer.start(timer, seconds)
    return true
end

return Cooldown
