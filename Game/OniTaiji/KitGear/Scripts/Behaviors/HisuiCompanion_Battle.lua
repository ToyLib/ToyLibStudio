---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action, self.wait, self.side = nil, 0, 1
    self.last, self.slash = nil, false
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.wait = self.slash and 0 or ctx:param("attackCooldownSec")
        self.side = -self.side
    end
    local d = ctx:distance()
    if not d then return end
    self.wait = math.max(0, self.wait - dt)
    if d >= 6 then
        self.last, self.slash = nil, false
    end
    if d > 10 then
        ctx:request("ToyKit.Chase")
    elseif d < 6 then
        if not self.slash and d <= ctx:param("attackRange") then
            local result, handle = ctx:request("ToyKit.Melee")
            if result == "Started" then
                self.action, self.slash = handle, true
                return
            end
        end
        -- 後退しても距離が開かないときは横へ抜ける。
        if self.last and d <= self.last + 0.001 then
            ctx:request("ToyKit.Strafe", {x = self.side})
            self.last = nil
        else
            ctx:request("ToyKit.Retreat")
            self.last = d
        end
    elseif self.wait > 0 then
        ctx:request("ToyKit.Observe")
    else
        local result, handle = ctx:request("OniTaiji.FeatherVolley")
        if result == "Started" then
            self.action = handle
        else
            ctx:request("ToyKit.Strafe", {x = self.side})
        end
    end
end

return Battle
