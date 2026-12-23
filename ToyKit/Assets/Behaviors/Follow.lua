---@type StateBehavior
local Follow = {}

function Follow:onEnter()
    self.mode = "rest"
end

function Follow:onTick(ctx)
    local d = ctx:distance()
    local stop = ctx:param("stopDistance")
    if not d or d <= stop then
        self.mode = "rest"
    elseif d >= ctx:param("catchUpDistance") then
        self.mode = "run"
    elseif (self.mode == "run" and d <= ctx:param("resumeDistance")) or
           (self.mode == "rest" and d >= ctx:param("startDistance")) then
        self.mode = "walk"
    end

    if self.mode == "rest" then
        ctx:request("ToyKit.Idle")
    elseif self.mode == "run" then
        ctx:request("ToyKit.RunToTarget", {speed = ctx:param("runSpeed"), stopDistance = stop})
    else
        ctx:request("ToyKit.AdjustDistance", {speed = ctx:param("walkSpeed"), stopDistance = stop})
    end
end

return Follow
