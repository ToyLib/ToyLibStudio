-- 近づきすぎると後ずさりし、離れるとついてくる。
local function changeState(self, state)
    if self.state == state then return end
    self.state = state
    print("ShyNPC", state)
end

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if not distance or dt <= 0 then
        changeState(self, "Waiting")
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end

    self:lookAtTarget()
    if distance < 3 then
        changeState(self, "Backing away")
        self:moveForward(-math.min(3, (3 - distance) / dt))
    elseif distance > 7 then
        changeState(self, "Following")
        self:moveForward(math.min(2, (distance - 7) / dt))
    else
        changeState(self, "Watching")
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end
    self:playAnimation(self.walkClip)
end
