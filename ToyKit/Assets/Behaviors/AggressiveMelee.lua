local ActionWait = require("ToyKit.Utilities.ActionWait")
local Cooldown = require("ToyKit.Utilities.Cooldown")

-- 間合いに入ったら即攻撃。次の一撃までの待ち時間も相手を追い続ける。
---@type StateBehavior
local AggressiveMelee = {}

function AggressiveMelee:onEnter()
    self.attack = nil
    self.cooldown = Cooldown.new()
end

function AggressiveMelee:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local waiting = ActionWait.poll(ctx, self.attack)
        if waiting then
            return
        end
        self.attack = nil
        Cooldown.start(self.cooldown, ctx:param("attackCooldownSec"))
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter()
        ctx:request("ToyKit.Idle")
        return
    end

    Cooldown.update(self.cooldown, dt)
    if distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
        return
    end
    if not Cooldown.ready(self.cooldown) then
        ctx:request("ToyKit.Observe")
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return AggressiveMelee
