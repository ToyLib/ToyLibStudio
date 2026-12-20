-- 注視の状態と入場回数を別々に管理する、旧 onUpdate API のサンプル。
-- Roam から Watch に入るたび、同じ self の訪問回数が増える。
parameters = { noticeDistance = 8 }

-- この例では onStart で一度だけ初期化し、再入場時の onEnter では回数を引き継ぐ。
function onStart(self)
    self.visits = 0
end

-- 入場を一回分記録し、待機モーションで相手を待つ。
function onEnter(self)
    self.visits = self.visits + 1
    self:playAnimation(self.idleClip)
end

-- 注視距離の内側に相手がいる間だけ、その方向を向いて Watching と記録する。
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

-- 訪問回数は残したまま、注視を終えて Watch を離れたことを記録する。
function onExit(self)
    self.state = "Away"
end
