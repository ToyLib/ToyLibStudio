---@type StateBehavior
local Chase = {}

function Chase:onEnter()
    self.pursuing = false
end

function Chase:onTick(ctx)
    local d = ctx:distance()
    local stop = ctx:param("stopDistance")
    self.pursuing = d and d > stop and d <= ctx:param("loseDistance") and (self.pursuing or ctx:canSee())
    if self.pursuing then
        ctx:requestSlot("runToTarget", {speed = ctx:param("moveSpeed"), stopDistance = stop})
    else
        ctx:requestSlot("idle")
    end
end

return Chase
