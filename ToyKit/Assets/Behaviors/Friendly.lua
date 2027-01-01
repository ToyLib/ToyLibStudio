---@type StateBehavior
local Friendly = {}

function Friendly:onEnter()
    self.greeted = false
end

-- Character.Greeted を StateGraph で受け取ると、会話や演出に切り替えられる。
function Friendly:onTick(ctx)
    local distance = ctx:distance()
    local stop = ctx:param("greetDistance")
    if not distance or distance > ctx:param("noticeDistance") then
        self.greeted = false
        ctx:requestSlot("idle")
    elseif not self.greeted and distance > stop + 0.001 then
        ctx:requestSlot("adjustDistance", {stopDistance = stop, speed = ctx:param("approachSpeed")})
    else
        ctx:requestSlot("idle")
        ctx:requestSlot("faceTarget")
        if not self.greeted then
            self.greeted = true
            ctx:emitSignal("Character.Greeted")
        end
    end
end

return Friendly
