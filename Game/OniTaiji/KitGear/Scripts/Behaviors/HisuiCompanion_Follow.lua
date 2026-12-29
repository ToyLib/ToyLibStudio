local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local Follow = {}

function Follow:onEnter()
    self.moving, self.flying = false, false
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
    self.moving = Distance.following(d, self.moving, ctx:param("followDistance"), stop)
    if flight == 2 then
        if self.moving then
            stopHover(self, ctx)
            ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
            return
        end
        -- 短い停止なら降りずに待つ。リーダーを失った場合はすぐ降下する。
        self.rest = self.rest + dt
        if not d or d < 0 or self.rest >= 0.5 then
            stopHover(self, ctx)
            self.flying = false
            ctx:request("ToyKit.Land")
        elseif not self.hover then
            local result, handle = ctx:request("ToyKit.PlayMotion", {name = "hover", loop = true})
            if result == "Started" then self.hover = handle end
        end
        return
    end
    if flight ~= 0 then return end
    if self.flying then
        -- 天井や被弾で降ろされた直後は、歩いて離陸地点を変える。
        stopHover(self, ctx)
        self.flying, self.walk = false, 1
    end
    self.walk = math.max(0, self.walk - dt)
    if not self.moving then
        ctx:request("ToyKit.Idle")
    elseif self.walk == 0 and ctx:request("ToyKit.TakeOff") == "Started" then
        self.flying = true
    else
        ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
    end
end

return Follow
