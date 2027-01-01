-- 各 State の待ち時間、再生ハンドル、次の動作をまとめて管理する。
local Variation = {}

local function wait(state)
    state.handle = nil
    state.left = state.low + math.random() * (state.high - state.low)
end

function Variation.new(actions, low, high, mode, randomFirst, avoidRepeat)
    local state = {actions = actions, low = low, high = high, mode = mode,
                   avoidRepeat = avoidRepeat, index = 1, direction = 1}
    if randomFirst and #actions > 1 then
        state.index = 1 + math.floor(math.random() * #actions)
    end
    wait(state)
    return state
end

function Variation.cancel(state, ctx)
    if state.handle then
        ctx:cancel(state.handle)
        wait(state)
    end
end

local function advance(state)
    local count = #state.actions
    if count < 2 then return end
    if state.mode == 2 then
        if state.avoidRepeat then
            state.index = 1 + (state.index + math.floor(math.random() * (count - 1))) % count
        else
            state.index = 1 + math.floor(math.random() * count)
        end
    elseif state.mode == 1 then
        state.index = state.index % count + 1
    else
        if state.index == count then state.direction = -1 end
        if state.index == 1 then state.direction = 1 end
        state.index = state.index + state.direction
    end
end

-- 終了を確認したフレームから待ち時間を進める。再生できなければ同じ動作を次回試す。
function Variation.tick(state, ctx, dt, idle)
    if state.handle then
        if ctx:status(state.handle) == "Running" then return end
        wait(state)
    end
    state.left = state.left - dt
    if state.left > 0 or #state.actions == 0 then
        idle(ctx)
        return
    end
    local result, handle = state.actions[state.index](ctx)
    if result == "Started" then
        state.handle = handle
        advance(state)
    else
        wait(state)
    end
end

return Variation
