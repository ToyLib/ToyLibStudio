local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local FollowLeader = {}

function FollowLeader:onEnter()
    self.running = false
end

function FollowLeader:onTick(ctx)
    local stop = ctx:param("stopDistance")
    self.running = ctx:trait("routeBlocked") > 0 or Distance.following(ctx:trait("leaderDistance"), self.running, ctx:param("followDistance"), stop)
    if self.running then
        ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
    else
        ctx:request("ToyKit.Idle")
    end
end

return FollowLeader
