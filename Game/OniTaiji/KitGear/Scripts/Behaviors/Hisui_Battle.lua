local Flight = require("ToyKit.Utilities.Flight")
---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.air, self.action = false, nil
    self.wait, self.retreat, self.recovery = 0, 0, 0
    self.side = 1
end

function Battle:onTick(ctx, dt)
    local flight = ctx:trait("flight")
    local d = ctx:distance()
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        if self.air then
            ctx:request("ToyKit.Land")
        else
            self.wait = ctx:param("attackCooldownSec")
            self.retreat = ctx:param("retreatSec")
        end
    end

    if self.air and flight == Flight.Grounded then
        self.air, self.recovery = false, 1.5
    end
    if flight == Flight.AtAltitude then
        if not d or d <= 4 or self.shot then
            ctx:request("ToyKit.Land")
        elseif self.glide > 0 then
            self.glide = self.glide - dt
            ctx:request("ToyKit.Glide", {x = self.side})
        else
            ctx:request("ToyKit.Hover")
            local result, handle = ctx:request("OniTaiji.FeatherVolley")
            if result == "Started" then
                self.shot, self.action = true, handle
            elseif self.retry then
                ctx:request("ToyKit.Land")
            else
                self.retry, self.glide = true, ctx:param("strafeSec")
            end
        end
        return
    end
    if flight ~= Flight.Grounded or not d then return end
    self.wait = math.max(0, self.wait - dt)
    self.recovery = math.max(0, self.recovery - dt)
    if self.recovery > 0 then
        ctx:request("ToyKit.Observe")
        return
    end
    -- 近接後の離脱は一度だけ。壁に詰まったら残りの待機時間は相手を向く。
    if self.retreat > 0 and d < 6 and (not self.last or d > self.last + 0.001) then
        self.retreat, self.last = self.retreat - dt, d
        ctx:request("ToyKit.Retreat")
        return
    end
    self.retreat, self.last = 0, nil
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
    elseif d >= 6 and d <= 12 and ctx:request("ToyKit.TakeOff") == "Started" then
        self.air, self.shot, self.retry, self.glide = true, false, false, 0
        self.side = -self.side
    elseif d <= 4 and d <= ctx:trait("meleeReach") then
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then
            self.action = handle
        end
    else
        ctx:request("ToyKit.Chase")
    end
end

return Battle
