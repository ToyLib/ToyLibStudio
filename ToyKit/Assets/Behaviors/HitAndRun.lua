local ActionWait = require("ToyKit.Utilities.ActionWait")

-- 一撃を終えたら背を向けて離脱し、振り返ってから追い直す。
---@type StateBehavior
local HitAndRun = {}

function HitAndRun:onEnter()
    self.attack = nil
    self.escape, self.watch = 0, 0
end

function HitAndRun:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local waiting, status = ActionWait.poll(ctx, self.attack)
        if waiting then
            return
        end
        self.attack = nil
        -- 被弾などで攻撃が中断された場合は離脱を挟まない。
        if status == "Completed" then
            self.escape = ctx:param("retreatSec")
            self.watch = ctx:param("observeSec")
        end
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter()
        ctx:request("ToyKit.Idle")
        return
    end

    if self.escape > 0 then
        ctx:request("ToyKit.Retreat")
        self.escape = self.escape - dt
        return
    elseif self.watch > 0 then
        ctx:request("ToyKit.Observe")
        self.watch = self.watch - dt
        return
    end
    if distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return HitAndRun
