-- 近づきすぎると後ずさりし、離れるとついてくる。
-- この例は onUpdate と self の操作 API を使う。現在の Roam 用スクリプトは onTick と ctx を使う。
parameters = {
    escapeDistance = 3,
    followDistance = 7,
    escapeSpeed = 3,
    followSpeed = 2,
}

-- 前回と異なる動作に切り替わったときだけ状態名を記録し、ログに出力する。
local function changeState(self, state)
    if self.state == state then
        return
    end
    self.state = state
    print("ShyNPC", state)
end

-- 相手を向いたまま、近ければ後退し、遠ければ前進する。二つの境界の間では立ち止まる。
function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if not distance or dt <= 0 then
        changeState(self, "Waiting")
        self:stop()
        self:playAnimation(self.idleClip)
        return
    end

    self:lookAtTarget()
    -- 移動量が境界までの距離を超えないよう、残り距離を dt で割って速度の上限にする。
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
