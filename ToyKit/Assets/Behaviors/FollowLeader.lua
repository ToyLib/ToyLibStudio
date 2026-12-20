---@type StateBehavior
local FollowLeader = {}

function FollowLeader:onEnter()
    self.running = false
end

function FollowLeader:onTick(ctx)
    local stop = ctx:param("stopDistance")
    local threshold = self.running and stop or ctx:param("followDistance")
    self.running = ctx:trait("leaderDistance") > threshold
    if self.running then
        ctx:request("ToyKit.FollowLeader", {stopDistance = stop})
    else
        ctx:request("ToyKit.Idle")
    end
end

return FollowLeader
