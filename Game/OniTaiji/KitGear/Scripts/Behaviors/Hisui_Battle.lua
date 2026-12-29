local Flight = require("ToyKit.Utilities.Flight")
local Volley = require("HisuiVolley")

-- HisuiVolley が要求する行動を宣言する。
-- @action ToyKit.Glide
-- @action ToyKit.Hover
-- @action OniTaiji.FeatherVolley
-- @action OniTaiji.SeekVolleyPath

---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.air, self.action, self.glide, self.retry = false, nil, 0, false
    self.wait, self.retreat = 0, 0
    self.side = 1
end

function Battle:onTick(ctx, dt)
    local flight = ctx:trait("flight")
    local d = ctx:distance()
    local status = Volley.poll(self, ctx)
    if status == "busy" or status == "landing" then return end
    if status == "melee" then
        self.wait = ctx:param("attackCooldownSec")
        self.retreat = ctx:param("retreatSec")
    end
    if flight == Flight.AtAltitude then
        if not d or d <= 4 then
            ctx:request("ToyKit.Land")
        else
            Volley.aim(self, ctx, dt, ctx:param("strafeSec"))
        end
        return
    end
    if flight ~= Flight.Grounded or not d then return end
    self.air = false
    self.wait = math.max(0, self.wait - dt)
    if ctx:request("OniTaiji.WaitVolley") == "Started" then return end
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
        self.air, self.retry, self.glide = true, false, 0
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
