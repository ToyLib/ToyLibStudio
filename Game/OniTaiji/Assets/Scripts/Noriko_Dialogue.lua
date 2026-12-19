---@type StateBehavior
local Talk = {}

function Talk:onEnter(ctx)
    ctx:request("ToyKit.Idle")
    ctx:request("ToyKit.FaceTarget")
end

return Talk
