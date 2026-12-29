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
        self.wait = ctx:param("attackCooldownSec")
    end

    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
        return
    end
    if distance > ctx:param("attackRange") then
        ctx:request("ToyKit.Chase")
        return
    end

    local result, handle
    if self.smash then
        result, handle = ctx:request("OniTaiji.OverheadSmash")
    else
        result, handle = ctx:request("OniTaiji.Sweep")
    end
    if result == "Started" then
        self.action = handle
        self.smash = not self.smash
    else
        self.wait = 0.15
    end
end

return Battle
