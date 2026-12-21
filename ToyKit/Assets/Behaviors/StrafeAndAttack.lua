local ActionWait = require("ToyKit.Utilities.ActionWait")
local Random = require("ToyKit.Utilities.Random")

-- 攻撃前に円弧を描いて回り込む。左右の選択は回り込み開始時に一度だけ行う。
---@type StateBehavior
local StrafeAndAttack = {}

function StrafeAndAttack:onEnter()
    self.attack = nil
    self.side = nil
end

function StrafeAndAttack:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local waiting = ActionWait.poll(ctx, self.attack)
        if waiting then
            return
        end
        self.attack = nil
        self.side = nil
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter()
        ctx:request("ToyKit.Idle")
        return
    end

    if distance > ctx:trait("meleeReach") then
        self.side = nil
        ctx:request("ToyKit.Chase")
        return
    end
    if not self.side then
        self.side = Random.side()
        self.left = ctx:param("strafeSec")
    end
    if self.left > 0 and distance >= 0.1 then
        ctx:request("ToyKit.Strafe", {x = self.side})
        self.left = self.left - dt
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return StrafeAndAttack
