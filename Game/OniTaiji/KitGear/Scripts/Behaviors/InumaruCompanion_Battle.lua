---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action, self.wait = nil, 0
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.wait = self.rushing and 0.35 or ctx:param("attackCooldownSec")
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
        return
    end

    -- 突進の再使用待ちは個体側で管理し、追従から戻っても維持する。
    if distance >= 4 and distance <= 9 then
        local result, handle = ctx:request("OniTaiji.GuardRush")
        if result == "Started" then
            self.action, self.rushing = handle, true
            return
        end
    end
    if distance <= ctx:param("attackRange") then
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then
            self.action, self.rushing = handle, false
            return
        end
    end
    ctx:request("ToyKit.Chase")
end

return Battle
