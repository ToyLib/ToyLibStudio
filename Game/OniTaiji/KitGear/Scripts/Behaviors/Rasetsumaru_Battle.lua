-- 攻撃中の向きは開始時のまま。空振りしても次の技の前に隙を作る。
---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action = nil
    self.wait = 0
    self.smash = false
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        -- 咆哮後は手数を増やし、大技をかわしたときの反撃時間は確保する。
        local cooldown = ctx:param("attackCooldownSec") * (self.enraged and 0.75 or 1)
        self.wait = cooldown + (self.heavy and 0.8 or 0)
    end

    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
        return
    end
    local roar = not self.enraged and (ctx:trait("healthRatio") or 1) <= ctx:param("lowHpRatio")
    local special = self.enraged and not self.heavy
    local far = distance > ctx:param("attackRange")
    if not roar and far and (not special or distance > 7) then
        ctx:request("ToyKit.Chase")
        return
    end

    local result, handle
    if roar then
        result, handle = ctx:request("OniTaiji.Roar")
    elseif special and far then
        result, handle = ctx:request("OniTaiji.LeapSmash")
    elseif special then
        result, handle = ctx:request("OniTaiji.FuryCombo")
    elseif self.smash then
        result, handle = ctx:request("OniTaiji.OverheadSmash")
    else
        result, handle = ctx:request("OniTaiji.Sweep")
    end
    if result == "Started" then
        self.action = handle
        self.heavy = special
        if roar then
            self.enraged = true
        elseif not special then
            self.smash = not self.smash
        end
    else
        self.wait = 0.15
    end
end

return Battle
