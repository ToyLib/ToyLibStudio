-- 相手を追って近接攻撃を仕掛け、一撃ごとに後退して様子を見るか、横に回り込むかを選ぶ。
-- Battle ステート内の短い動作を self.mode で管理する。
-- 戦闘を抜ける条件と遷移先は各キャラクターの StateGraph が担当する。
---@type StateBehavior
local Battle = {}

-- 前の攻撃のハンドルを手放し、追跡と攻撃間隔の計測を始める。
local function chase(self)
    -- 追跡を始めた時点から次の攻撃までの時間を測る。接近にかかった時間も含む。
    self.mode, self.time, self.attack = "chase", 0, nil
end

-- 横移動の開始時に左右どちらへ回り込むかを決め、経過時間をリセットする。
local function strafe(self)
    self.mode, self.time = "strafe", 0
    -- 横移動中に左右が入れ替わらないよう、開始時だけ方向を抽選する。
    self.side = math.random() < 0.5 and -1 or 1
end

-- 攻撃の終了を待ち、完了状況と相手との距離、残り HP から次の動きを選ぶ。
local function afterAttack(self, ctx, distance)
    -- 攻撃は複数フレームにまたがる。開始時に受け取ったハンドルで同じ一撃を追う。
    local status = ctx:status(self.attack)
    if status == "Running" then
        return
    end

    -- 中断された場合や、相手が大きく離れた場合は後退せずに追い直す。
    if status ~= "Completed" or distance > 2 * ctx:param("attackRange") then
        chase(self)
        return
    end

    -- 残り HP は実行中の観測値、低 HP の境界と後退率はステートの設定値。
    local ratio = ctx:trait("healthRatio")
    local low = ratio ~= nil and ratio <= ctx:param("lowHpRatio")
    local chance = ctx:param(low and "lowHpRetreatChance" or "retreatChance")
    if math.random() < chance then
        self.mode, self.time = "retreat", 0
    else
        strafe(self)
    end
end

-- 後退の後は必ず観察を挟む。観察後は追跡に戻るか、横移動を経て追跡に戻る。
local function updateMode(self, ctx, distance)
    if self.mode == "attack" then
        afterAttack(self, ctx, distance)
    elseif self.mode == "retreat" then
        if self.time >= ctx:param("retreatSec") then
            self.mode, self.time = "observe", 0
        end
    elseif self.mode == "observe" then
        if self.time < ctx:param("observeSec") then
            return
        end
        if math.random() < ctx:param("strafeAfterObserveChance") then
            strafe(self)
        else
            chase(self)
        end
    elseif self.mode == "strafe" then
        if self.time >= ctx:param("strafeSec") then
            chase(self)
        end
    end
end

-- 追跡しながら攻撃間隔と間合いを確認し、近接攻撃が始まった場合だけハンドルを保存する。
local function chaseAndAttack(self, ctx, distance)
    ctx:request("ToyKit.Chase")

    -- meleeReach は相手の当たり判定と踏み込みを考慮した、実際に攻撃を始められる距離。
    if self.time < ctx:param("attackCooldownSec") then
        return
    end
    if distance > ctx:trait("meleeReach") then
        return
    end

    -- 開始できなければ追跡を続け、次のフレームで再判定する。
    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.mode, self.attack = "attack", handle
    end
end

-- 戦闘に入るたびに追跡から始め、前回の戦闘の途中経過を持ち越さない。
function Battle:onEnter()
    chase(self)
end

-- 対象との距離が取れる間だけ時間を進め、切り替え後の動作に対応する Action を要求する。
function Battle:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then
        return
    end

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
