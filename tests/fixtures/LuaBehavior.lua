function onStart(self)
    self.speed = 2
    self:playAnimation(3)
end

function onUpdate(self, dt)
    if self:distanceToTarget() then
        self:lookAtTarget()
        self:moveForward(self.speed)
        self.speed = self.speed + dt
    else
        self:moveForward(10)
        self:stop()
    end
end

function onInput(self)
    self:jump()
    self:selectNextTarget()
    error("test input failure")
end
