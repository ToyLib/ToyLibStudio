-- 徘徊・警戒・逃走を切り替える。被弾時の戦闘開始は StateGraph が担当する。
-- 歩行目標を消し、次の行き先を決めるまで設定時間だけ休む。
local function rest(self, ctx)
    self.goal = nil
    self.left = ctx:param("waitMin") + math.random() * (ctx:param("waitMax") - ctx:param("waitMin"))
    ctx:requestSlot("idle")
end

-- 休憩と出現地点を中心とした円周上の目標への歩行を交互に繰り返す。
local function roam(self, ctx, dt)
    -- self.left は休憩または歩行の残り時間。目標点の有無で次の区間を決める。
    if self.left <= 0 then
        if self.goal then
            rest(self, ctx)
        else
            local angle = math.random() * math.pi * 2
            local radius = ctx:param("radius")
            self.goal = {x = radius * math.cos(angle), z = radius * math.sin(angle)}
            self.left = ctx:param("walkMin") + math.random() * (ctx:param("walkMax") - ctx:param("walkMin"))
        end
    end
    if self.goal then
        -- 目標は出現地点からの相対座標。残り時間に合わせて毎フレーム速度を補正する。
        local distance = ctx:offsetDistance(self.goal.x, self.goal.z)
        self.goal.speed = math.max(0.01, distance / math.max(dt, self.left))
        ctx:requestSlot("walkToOffset", self.goal)
    end
    self.left = self.left - dt
end

---@type StateBehavior
local WanderAndFlee = {}

-- 警戒・逃走・観察の時間は徘徊用の self.left と分けて管理する。
local function start(self, mode, duration)
    self.mode, self.timer = mode, duration
end

-- 逃走や観察の継続時間を、ステートに設定した最小値と最大値の間から選ぶ。
local function duration(ctx, key)
    local low = ctx:param(key .. "DurationMin")
    local high = ctx:param(key .. "DurationMax")
    return low + math.random() * (high - low)
end

-- 徘徊に入るときも帰還を終えたときも、まず足を止めて次の歩行を待つ。
function WanderAndFlee:onEnter(ctx)
    self.mode = "roam"
    rest(self, ctx)
end

-- 相手を見つけた瞬間の距離と負傷の有無から、逃げるか警戒するかを決める。
local function reactToTarget(self, ctx, near)
    -- 近距離では必ず逃げる。遠くても負傷中は警戒より逃走を選びやすい。
    local ratio = ctx:trait("healthRatio")
    local chance = ratio ~= nil and ratio < 1 and ctx:param("injuredFleeChance") or ctx:param("fleeChance")
    if near or math.random() < chance then
        start(self, "run", duration(ctx, "flee"))
    else
        start(self, "alert", ctx:param("alertMin") + math.random() * (ctx:param("alertMax") - ctx:param("alertMin")))
    end
end

-- 相手との距離と動作の残り時間を調べ、徘徊・警戒・逃走・観察・帰還を切り替える。
local function updateMode(self, ctx, distance, close)
    local near = distance and distance <= ctx:param("resumeFleeDistance")
    local safe = ctx:param("safeDistance")

    if self.mode == "roam" then
        if not close and ctx:canSee() then
            reactToTarget(self, ctx, near)
        end
        return
    end

    -- 帰還中は相手の再接近を優先する。出現地点まで戻れたら休憩からやり直す。
    if self.mode == "return" then
        if distance and distance <= safe then
            start(self, "watch", duration(ctx, "observe"))
        elseif ctx:offsetDistance() <= 0.1 then
            self:onEnter(ctx)
        end
        return
    end

    -- 見失ったときと至近距離に入ったときは、現在の動作の終了を待たずに切り替える。
    if not distance or distance > ctx:param("loseDistance") then
        start(self, "return", 0)
        return
    end
    if close then
        self:onEnter(ctx)
        return
    end
    if self.timer > 0 then
        return
    end

    -- 逃走直後は一度観察する。観察後、近ければ再び逃げ、安全圏を越えたら帰る。
    if self.mode == "run" then
        start(self, "watch", duration(ctx, "observe"))
    elseif near then
        start(self, "run", duration(ctx, "flee"))
    elseif self.mode == "alert" then
        start(self, "watch", duration(ctx, "observe"))
    elseif distance > safe then
        start(self, "return", 0)
    end
end

-- 動作を選んでから、その動作のタイマーだけを進める。至近距離では徘徊を一時停止する。
function WanderAndFlee:onTick(ctx, dt)
    local distance = ctx:distance()
    local close = distance and distance <= ctx:param("stopRange")
    updateMode(self, ctx, distance, close)

    if self.mode == "roam" then
        -- 至近距離では立ち止まり、徘徊の残り時間も進めない。
        if close then
            ctx:requestSlot("idle")
        else
            roam(self, ctx, dt)
        end
        return
    end

    self.timer = self.timer - dt
    if self.mode == "return" then
        ctx:requestSlot("returnHome")
    elseif self.mode == "run" then
        ctx:requestSlot("flee")
    elseif self.mode == "alert" then
        ctx:requestSlot("alert")
    else
        ctx:requestSlot("observe")
    end
end

return WanderAndFlee
