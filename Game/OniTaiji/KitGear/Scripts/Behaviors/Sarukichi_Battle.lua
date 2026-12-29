---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action = nil
    self.wait = 0
    self.last = nil
end

function Battle:onTick(ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.wait = ctx:param("attackCooldownSec") + (self.last == "overhead" and 0.6 or 0)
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

    -- 接近されたら薙ぎ払い、突きや薙ぎ払いの後は振り下ろしで隙を作る。
    local result, handle, move
    if self.last == "thrust" or self.last == "sweep" then
        move = "overhead"
        result, handle = ctx:request("OniTaiji.Overhead")
    elseif distance <= 1.8 then
        move = "sweep"
        result, handle = ctx:request("OniTaiji.SpinSweep")
    else
        move = "thrust"
        result, handle = ctx:request("OniTaiji.TripleThrust")
    end
    if result == "Started" then
        self.last = move
        self.action = handle
    else
        self.wait = 0.15
    end
end

return Battle
