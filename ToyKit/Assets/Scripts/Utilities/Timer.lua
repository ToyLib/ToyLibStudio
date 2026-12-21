-- 秒単位のカウントダウン。個体の self に new() の戻り値を保存する。
local Timer = {}

function Timer.new(seconds)
    return {remaining = math.max(0, seconds or 0)}
end

function Timer.start(timer, seconds)
    timer.remaining = math.max(0, seconds)
end

function Timer.ready(timer)
    return timer.remaining <= 0
end

-- 期限を迎えたフレームにだけ true を返す。開始時から 0 の場合は ready で判定する。
function Timer.update(timer, dt)
    local before = timer.remaining
    timer.remaining = math.max(0, before - math.max(0, dt))
    return before > 0 and timer.remaining == 0
end

return Timer
