-- Battle ステート内の短い動作を self.mode で管理する。
-- 戦闘を抜ける条件と遷移先は各キャラクターの StateGraph が担当する。
---@type StateBehavior
local Battle = {}

local function chase(self)
    -- 追跡を始めた時点から次の攻撃までの時間を測る。接近にかかった時間も含む。
    self.mode, self.time, self.attack = "chase", 0, nil
end

local function strafe(self)
    self.mode, self.time = "strafe", 0
    -- 横移動中に左右が入れ替わらないよう、開始時だけ方向を抽選する。
    self.side = math.random() < 0.5 and -1 or 1
end

local function afterAttack(self, ctx, distance)
    -- 攻撃は複数フレームにまたがる。開始時に受け取ったハンドルで同じ一撃を追う。
    local status = ctx:status(self.attack)
    if status == "Running" then return end

    -- 中断された場合や、相手が大きく離れた場合は後退せずに追い直す。
    if status ~= "Completed" or distance > 2 * ctx:param("attackRange") then
        chase(self)
        return
    end

    -- 残り HP は実行中の観測値、低 HP の境界と後退率はステートの設定値。
    local low = ctx:trait("healthRatio") <= ctx:param("lowHpRatio")
    local chance = ctx:param(low and "lowHpRetreatChance" or "retreatChance")
    if math.random() < chance then
        self.mode, self.time = "retreat", 0
    else
        strafe(self)
    end
end

local function updateMode(self, ctx, distance)
    if self.mode == "attack" then
        afterAttack(self, ctx, distance)
    elseif self.mode == "retreat" then
        if self.time >= ctx:param("retreatSec") then
            self.mode, self.time = "observe", 0
        end
    elseif self.mode == "observe" then
        if self.time < ctx:param("observeSec") then return end
        if math.random() < ctx:param("strafeAfterObserveChance") then
            strafe(self)
        else
            chase(self)
        end
    elseif self.mode == "strafe" then
        if self.time >= ctx:param("strafeSec") then chase(self) end
    end
end

local function chaseAndAttack(self, ctx, distance)
    ctx:request("ToyKit.Chase")

    -- meleeReach は相手の当たり判定と踏み込みを考慮した、実際に攻撃を始められる距離。
    if self.time < ctx:param("attackCooldownSec") then return end
    if distance > ctx:trait("meleeReach") then return end

    -- 開始できなければ追跡を続け、次のフレームで再判定する。
    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.mode, self.attack = "attack", handle
    end
end

function Battle:onEnter()
    chase(self)
end

function Battle:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then return end

    -- 切り替えたフレームから次の動作を実行する。攻撃中は継続中の Melee に任せる。
    self.time = self.time + dt
    updateMode(self, ctx, distance)

    if self.mode == "chase" then
        chaseAndAttack(self, ctx, distance)
    elseif self.mode == "retreat" then
        ctx:request("ToyKit.Retreat")
    elseif self.mode == "observe" then
        ctx:request("ToyKit.Observe")
    elseif self.mode == "strafe" then
        ctx:request("ToyKit.Strafe", {x = self.side})
    end
end

return Battle
