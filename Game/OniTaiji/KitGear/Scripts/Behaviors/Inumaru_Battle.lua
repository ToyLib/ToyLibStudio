-- 犬丸は二連撃後に回り込む。低HPでは三連撃後に反撃の隙を作る。
---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.attack, self.combo = nil, 0
    self.wait, self.cooldown = 0, 0
    self.rush, self.rushCooldown = nil, 0
    self.side = math.random() < 0.5 and -1 or 1
end

function Battle:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then return end

    self.rushCooldown = self.rushCooldown - dt
    if self.rush then
        if ctx:status(self.rush) == "Running" then return end
        self.rush = nil
        self.cooldown = ctx:param("attackCooldownSec") * 0.35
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
                self.cooldown = self.cooldown * 0.35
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
    if self.rushCooldown <= 0 and distance >= 8 and distance > reach then
        local result, handle = ctx:request("OniTaiji.InumaruRush")
        if result == "Started" then
            self.rush, self.rushCooldown = handle, 3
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

return Battle
