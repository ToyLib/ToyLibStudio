local ActionWait = require("ToyKit.Utilities.ActionWait")
local Timer = require("ToyKit.Utilities.Timer")

---@type StateBehavior
local M = {}

function M:onEnter(ctx)
    self.attack = nil
    self.retreat = Timer.new()
end

function M:onTick(ctx, dt)
    -- 開始した攻撃が完了したときだけ次の段階に進みます。
    if self.attack then
        local waiting, status = ActionWait.poll(ctx, self.attack)
        if waiting then return end
        self.attack = nil
        if status == "Completed" then
            Timer.start(self.retreat, ctx:param("retreatSec"))
        end
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter(ctx)
        ctx:request("ToyKit.Idle")
    elseif not Timer.ready(self.retreat) then
        -- 攻撃後の行動を変更する場合はここを書き換えます。
        ctx:request("ToyKit.Retreat")
        Timer.update(self.retreat, dt)
    elseif distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
    else
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then self.attack = handle end
    end
end

return M
