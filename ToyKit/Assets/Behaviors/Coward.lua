local ActionWait = require("ToyKit.Utilities.ActionWait")
local Cooldown = require("ToyKit.Utilities.Cooldown")

-- HP が少ない間は戦闘を避け、安全距離まで逃げたら相手を観察する。
---@type StateBehavior
local Coward = {}

function Coward:onEnter()
    self.attack = nil
    self.cooldown = Cooldown.new()
end

function Coward:onTick(ctx, dt)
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

    local ratio = ctx:trait("healthRatio")
    if ratio and ratio <= ctx:param("lowHpRatio") then
        if distance < ctx:param("safeDistance") then
            ctx:request("ToyKit.Flee")
        else
            ctx:request("ToyKit.Observe")
        end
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

return Coward
