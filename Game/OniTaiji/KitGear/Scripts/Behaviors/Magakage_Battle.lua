-- 剣で間合いを詰め、黒炎と三つの逆転技を順に挟む。逃げ続けても詠唱に移る。
---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action = nil
    self.nextArt = 1
    self.elapsed = 0
    self.casting = false
    self.side = 0
end

function Battle:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then return end
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.elapsed = 0
        self.casting = not self.casting
        self.side = 0
        if math.random() < ctx:param("strafeAfterObserveChance") then
            self.side = math.random() < .5 and -1 or 1
        end
    end
    self.elapsed = self.elapsed + dt
    if self.elapsed < ctx:param("attackCooldownSec") then
        ctx:request("ToyKit.Observe")
        return
    end
    if self.side ~= 0 and self.elapsed < ctx:param("attackCooldownSec") + ctx:param("strafeSec") then
        ctx:request("ToyKit.Strafe", {x = self.side})
        return
    end
    if self.elapsed > 1.7 then self.casting = true end
    local reach = self.casting and 14 or ctx:trait("meleeReach")
    if distance <= reach then
        local result, handle
        if not self.casting then
            result, handle = ctx:request("ToyKit.Melee")
        elseif self.nextArt == 1 then
            result, handle = ctx:request("OniTaiji.BlackFireball")
        elseif self.nextArt == 2 then
            result, handle = ctx:request("OniTaiji.ShadowDrain")
        elseif self.nextArt == 3 then
            result, handle = ctx:request("OniTaiji.ShadowEcho")
        else
            result, handle = ctx:request("OniTaiji.ShadowCurse")
        end
        if result == "Started" then
            self.action = handle
            if self.casting then self.nextArt = self.nextArt % 4 + 1 end
            return
        end
    end
    ctx:request("ToyKit.Chase")
end

return Battle
