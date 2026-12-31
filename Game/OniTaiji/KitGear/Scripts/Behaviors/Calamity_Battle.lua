-- 六翼連弾、紅蓮砲、鉤爪。距離を取られたら鉤爪の代わりに次の斉射へ。
---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action = nil
    self.wait = .6
    self.phase = 1
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.wait = ctx:param("attackCooldownSec") + (self.phase == 3 and .8 or 0)
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
        return
    end
    if distance > 12 then
        ctx:request("ToyKit.Chase")
        return
    end
    if self.phase == 3 and distance > ctx:param("attackRange") then
        self.phase = 1
    end
    local result, handle
    if self.phase == 1 then
        result, handle = ctx:request("OniTaiji.WingVolley")
    elseif self.phase == 2 then
        result, handle = ctx:request("OniTaiji.CoreBeam")
    else
        result, handle = ctx:request("ToyKit.Melee")
    end
    if result == "Started" then
        self.action = handle
        self.phase = self.phase % 3 + 1
    else
        ctx:request("ToyKit.Chase")
    end
end

return Battle
