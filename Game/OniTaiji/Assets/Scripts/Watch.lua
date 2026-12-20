-- Roam から Watch に入るたび、同じ self の訪問回数が増える。
parameters = { noticeDistance = 8 }

-- この例では onStart で一度だけ初期化し、再入場時の onEnter では回数を引き継ぐ。
function onStart(self)
    self.visits = 0
end

function onEnter(self)
    self.visits = self.visits + 1
    self:playAnimation(self.idleClip)
end

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    -- 対象がいない場合も待機扱いにして、最後の注視状態を残さない。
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
