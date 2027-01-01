local Flight = require("ToyKit.Utilities.Flight")
local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local Follow = {}

function Follow:onEnter()
    self.moving, self.flying = false, false
    self.blocked, self.sliding, self.closest = 0, false, nil
    self.rest, self.walk, self.hover = 0, 0, nil
end

local function stopHover(self, ctx)
    if self.hover then
        ctx:cancel(self.hover)
        self.hover = nil
    end
    self.rest = 0
end

function Follow:onTick(ctx, dt)
    local d = ctx:trait("leaderDistance")
    local stop = ctx:param("stopDistance")
    local flight = ctx:trait("flight")
    -- 高台の縁で通常の停止距離に入っても、下段の上空に出るまで追従する。
    local downhill = ctx:trait("leaderGroundDrop") > ctx:param("dropHeight")
    if downhill then stop = math.min(stop, 0.5) end
    self.moving = downhill and d > stop or Distance.following(d, self.moving, ctx:param("followDistance"), stop)
    if flight == Flight.AtAltitude then
        if self.moving then
            stopHover(self, ctx)
            -- 坂の縁で前後に揺れていても、リーダーに近づけない時間を計る。
            if not self.sliding or ctx:trait("travelXZ") >= dt or not self.closest or d < self.closest - 0.2 then
                self.closest, self.blocked = d, 0
            else
                self.blocked = self.blocked + dt
            end
            if self.blocked >= ctx:param("blockedSec") then
                ctx:request("ToyKit.Land")
            else
                ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
                self.sliding = true
            end
            return
        end
        self.sliding = false
        -- 短い停止なら降りずに待つ。リーダーを失った場合はすぐ降下する。
        self.rest = self.rest + dt
        if not d or d < 0 or self.rest >= ctx:param("hoverSec") then
            stopHover(self, ctx)
            self.flying = false
            ctx:request("ToyKit.Land")
        elseif not self.hover then
            local result, handle = ctx:request("ToyKit.PlayMotion", {name = "hover", loop = true})
            if result == "Started" then self.hover = handle end
        end
        return
    end
    if flight ~= Flight.Grounded then return end
    if self.flying then
        -- 天井や被弾で降ろされた直後は、歩いて離陸地点を変える。
        stopHover(self, ctx)
        self.flying, self.walk = false, ctx:param("walkSec")
    end
    self.walk = math.max(0, self.walk - dt)
    if not self.moving then
        ctx:request("ToyKit.Idle")
    elseif self.walk == 0 and ctx:request("ToyKit.TakeOff") == "Started" then
        self.flying, self.sliding, self.blocked = true, false, 0
    else
        ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
    end
end

return Follow
