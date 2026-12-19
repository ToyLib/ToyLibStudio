---@type StateBehavior
local Follow = {}

function Follow:onEnter()
    self.running = false
end

function Follow:onTick(ctx)
    local distance = ctx:trait("leaderDistance")
    local threshold = self.running and "companion.stopDistance" or "companion.followDistance"
    -- A missing leader reports -1. Stay put until the leader returns.
    self.running = distance > ctx:trait(threshold)
    ctx:request(self.running and "ToyKit.FollowLeader" or "ToyKit.Idle")
end

return Follow
