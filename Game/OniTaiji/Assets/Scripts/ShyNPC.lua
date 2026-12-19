-- 近づきすぎると後ずさりし、離れるとついてくる。
function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if not distance or dt <= 0 then
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end

    self:lookAtTarget()
    if distance < 3 then
        self:moveForward(-math.min(3, (3 - distance) / dt))
    elseif distance > 7 then
        self:moveForward(math.min(2, (distance - 7) / dt))
    else
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end
    self:playAnimation(self.walkClip)
end
