-- Roam から Watch に入るたび、同じ self の訪問回数が増える。
parameters = { noticeDistance = 8 }

function onStart(self)
    self.visits = 0
end

function onEnter(self)
    self.visits = self.visits + 1
    self:playAnimation(self.idleClip)
end

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance <= parameters.noticeDistance then
        self.state = "Watching"
        self:lookAtTarget()
    else
        self.state = "Waiting"
    end
end

function onExit(self)
    self.state = "Away"
end
