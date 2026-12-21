-- 間合いに入ったら即攻撃。次の一撃までの待ち時間も相手を追い続ける。
---@type StateBehavior
local AggressiveMelee = {}

function AggressiveMelee:onEnter()
    self.attack = nil
    self.cooldown = 0
end

function AggressiveMelee:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local status = ctx:status(self.attack)
        if status == "Running" or status == "Suspended" then
            return
        end
        self.attack = nil
        self.cooldown = ctx:param("attackCooldownSec")
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter()
        ctx:request("ToyKit.Idle")
        return
    end

    self.cooldown = math.max(0, self.cooldown - dt)
    if distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
        return
    end
    if self.cooldown > 0 then
        ctx:request("ToyKit.Observe")
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return AggressiveMelee
