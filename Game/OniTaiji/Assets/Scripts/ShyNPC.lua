-- 近づきすぎると後ずさりし、離れるとついてくる。
parameters = {
    escapeDistance = 3,
    followDistance = 7,
    escapeSpeed = 3,
    followSpeed = 2,
}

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
    if distance < parameters.escapeDistance then
        changeState(self, "Backing away")
        self:moveForward(-math.min(parameters.escapeSpeed, (parameters.escapeDistance - distance) / dt))
    elseif distance > parameters.followDistance then
        changeState(self, "Following")
        self:moveForward(math.min(parameters.followSpeed, (distance - parameters.followDistance) / dt))
    else
        changeState(self, "Watching")
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end
    self:playAnimation(self.walkClip)
end
