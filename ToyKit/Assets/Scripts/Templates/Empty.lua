---@type StateBehavior
local M = {}

---@param ctx BehaviorContext
function M:onEnter(ctx)
    -- この State に入るたびに、個体ごとの変数を self に初期化します。
end

---@param ctx BehaviorContext
---@param input InputState
function M:onInput(ctx, input)
    -- 入力を使わない場合は、この関数を削除できます。
end

---@param ctx BehaviorContext
---@param dt number
function M:onTick(ctx, dt)
    -- 毎フレームの判断と Action の要求をここに書きます。dt の単位は秒です。
end

return M
