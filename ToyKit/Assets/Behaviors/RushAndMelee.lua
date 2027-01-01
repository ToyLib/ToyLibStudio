-- 連撃型は二連撃後に回り込む。低HPでは三連撃後に反撃の隙を作る。
---@type StateBehavior
local Battle = {}

function Battle:onEnter(ctx)
    self.action, self.attack, self.combo = nil, nil, 0
    self.wait, self.cooldown = 0, 0
    self.rush, self.rushCooldown = nil, 0
    self.side = ctx:param("combo") == 1 and math.random() < 0.5 and -1 or 1
end

local function combo(self, ctx, dt)
    local distance = ctx:distance()
    if not distance then return end

    self.rushCooldown = self.rushCooldown - dt
    if self.rush then
        if ctx:status(self.rush) == "Running" then return end
        self.rush = nil
        self.cooldown = ctx:param("attackCooldownSec") * ctx:param("comboFactor")
    end
    if self.attack then
        local status = ctx:status(self.attack)
        if status == "Running" then return end
        self.attack = nil
        self.cooldown = ctx:param("attackCooldownSec")
        local low = (ctx:trait("healthRatio") or 1) <= ctx:param("lowHpRatio")
        if status ~= "Completed" or distance > 2 * ctx:param("attackRange") then
            -- 中断されたり距離を取られたりしたら連撃を切って追い直す。
            self.combo = 0
        else
            self.combo = self.combo + 1
            if self.combo < (low and 3 or 2) then
                self.cooldown = self.cooldown * ctx:param("comboFactor")
            else
                self.combo = 0
                self.resting = low
                self.wait = ctx:param(low and "observeSec" or "strafeSec")
                self.side = -self.side
            end
        end
    end

    self.cooldown = self.cooldown - dt
    if self.wait > 0 then
        self.wait = self.wait - dt
        if self.resting then
            ctx:request("ToyKit.Observe")
        else
            ctx:request("ToyKit.Strafe", {x = self.side})
        end
        return
    end

    local reach = ctx:trait("meleeReach")
    -- 突進中の移動と命中判定は専用アクションに任せる。
    if self.rushCooldown <= 0 and distance >= ctx:param("rushDistance") and distance > reach then
        local result, handle = ctx:request("ToyKit.Rush")
        if result == "Started" then
            self.rush, self.rushCooldown = handle, ctx:param("rushInterval")
            self.combo = 0
            return
        end
    end

    ctx:request("ToyKit.Chase")
    if self.cooldown <= 0 and distance <= reach then
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then self.attack = handle end
    end
end

local function guard(self, ctx, dt)
    if self.action then
        local status = ctx:status(self.action)
        if status == "Running" or status == "Suspended" then return end
        self.action = nil
        self.wait = self.rushing and ctx:param("rushRecovery") or ctx:param("attackCooldownSec")
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:request("ToyKit.Observe")
        return
    end

    -- 突進の再使用待ちは個体側で管理し、追従から戻っても維持する。
    do
        local result, handle = ctx:request("ToyKit.Rush")
        if result == "Started" then
            self.action, self.rushing = handle, true
            return
        end
    end
    if distance <= ctx:param("attackRange") then
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then
            self.action, self.rushing = handle, false
            return
        end
    end
    ctx:request("ToyKit.Chase")
end

function Battle:onTick(ctx, dt)
    if ctx:param("combo") == 1 then
        combo(self, ctx, dt)
    else
        guard(self, ctx, dt)
    end
end

return Battle
