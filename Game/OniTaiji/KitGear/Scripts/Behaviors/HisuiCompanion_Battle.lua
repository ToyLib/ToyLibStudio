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
    self.action, self.wait, self.side = nil, 0, 1
    self.last, self.slash = nil, false
    self.air, self.glide, self.retry = false, 0, false
    self.adjust = 0
end

function Battle:onTick(ctx, dt)
    local status = Volley.poll(self, ctx)
    if status == "busy" or status == "landing" then return end
    if status == "melee" then
        self.side = -self.side
    end
    local d = ctx:distance()
    local flight = ctx:trait("flight")
    if flight == Flight.AtAltitude then
        -- 遷移直後は上昇中の場合もある。高度が安定した最初の判断で引き継ぐ。
        if not self.air then
            self.air, self.adjust = true, 1.2
        end
        if not d then
            ctx:request("ToyKit.Land")
        elseif d < 6 or d > 10 then
            if self.adjust <= 0 then
                ctx:request("ToyKit.Land")
                return
            end
            self.adjust = self.adjust - dt
            local speed = d < 6 and ctx:param("retreatSpeed") or ctx:param("moveSpeed")
            ctx:request("ToyKit.AdjustDistance", {stopDistance = 8, speed = speed})
        elseif ctx:request("OniTaiji.WaitVolley") ~= "Started" then
            Volley.aim(self, ctx, dt, 0.5)
        end
        return
    end
    if flight ~= Flight.Grounded or not d then return end
    -- 天井や遮蔽で撃てなかったら、離陸地点を変えてから再試行する。
    if self.air then
        self.air, self.wait, self.adjust = false, 0.5, 0
    end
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
        ctx:request("ToyKit.Strafe", {x = self.side})
    else
        -- 再使用待ちは個体側で降下中も進む。
        if ctx:request("OniTaiji.VolleyTakeOff") == "Started" then
            self.air, self.glide, self.retry, self.adjust = true, 0, false, 0
            self.side = -self.side
        else
            ctx:request("ToyKit.Observe")
        end
    end
end

return Battle
