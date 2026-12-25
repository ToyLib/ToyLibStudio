---@type StateBehavior
local Friendly = {}

function Friendly:onEnter()
    self.greeted = false
end

-- Event:Character.Greeted を StateGraph で受け取ると、会話や演出に切り替えられる。
function Friendly:onTick(ctx)
    local distance = ctx:distance()
    local stop = ctx:param("greetDistance")
    if not distance or distance > ctx:param("noticeDistance") then
        self.greeted = false
        ctx:request("ToyKit.Idle")
    elseif not self.greeted and distance > stop + 0.001 then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = stop, speed = ctx:param("approachSpeed")})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
        if not self.greeted then
            self.greeted = true
            ctx:emitSignal("Character.Greeted")
        end
    end
end

return Friendly
