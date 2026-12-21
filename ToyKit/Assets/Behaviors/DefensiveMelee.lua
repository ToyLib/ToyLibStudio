local ActionWait = require("ToyKit.Utilities.ActionWait")

-- 持ち場で構え、相手が間合いに留まったときだけ反撃する。
---@type StateBehavior
local DefensiveMelee = {}

function DefensiveMelee:onEnter()
    self.attack = nil
    self.guarding = 0
end

function DefensiveMelee:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local waiting = ActionWait.poll(ctx, self.attack)
        if waiting then
            return
        end
        self.attack = nil
        self.guarding = 0
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter()
        ctx:request("ToyKit.Idle")
        return
    end

    if distance > ctx:trait("meleeReach") then
        self.guarding = 0
        ctx:request("ToyKit.Observe")
        return
    end
    self.guarding = self.guarding + dt
    if self.guarding < ctx:param("guardSec") then
        ctx:request("ToyKit.Observe")
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return DefensiveMelee
