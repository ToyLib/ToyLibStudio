-- モーション名はキャラクターに設定されたクリップに対応する。
local function move(self)
    if self:pressed("A") then
        self:jump()
        self:playMotion("jump")
    elseif self:isAirborne() then
        self:playMotion("jump")
    elseif not self:isMoving() then
        self:playMotion("idle")
    elseif self:isTargetLocked() then
        self:playMotion("lockOnMove")
    else
        self:playMotion("run")
    end
end

local function attack(self)
    if self:pressed("X") then return "heal" end
    if self:pressed("B") then return "slash" end
    if self:pressed("Y") then return "fire" end
end

function onInput(self)
    if not self:isHitStopping() then
        if self:isMovable() then move(self) end
        if self:pressed("L1") then self:selectPrevTarget() end
        if self:pressed("R1") then self:selectNextTarget() end
        if self:down("L2") and self:isMovable() then
            return attack(self)
        end
    end

    -- ヒットストップ中もロック解除は受け付ける。
    if not self:down("L2") and self:pressed("B") then
        self:releaseTarget()
    end
end

-- hitStart と hitEnd はアニメーション全体を 1 としたときの割合。
local skills = {
    slash = { hitStart = 0.30, hitEnd = 0.55, range = 3, approach = 2.5 },
    fire  = { hitStart = 0.35, hitEnd = 0.55, mpCost = 10, cooldown = 2 },
    heal  = { hitStart = 0.35, hitEnd = 0.55, mpCost = 25, cooldown = 4, heal = 30 },
}

function onAttack(self, action, stats)
    local skill = skills[action]
    if stats.hp <= 0 and stats.maxHp > 0 then return false end
    if skill.mpCost and (not stats.magicReady or stats.mp < skill.mpCost) then
        return false
    end
    return skill
end

-- 生存中のみ呼ばれる。満タンでの詠唱を含め、従来のルールを維持する。
function onMpRegen(self, dt, mp, maxMp)
    return math.min(4 * dt, maxMp - mp)
end

-- Signal からは値だけが届く。発動時に false を返すと今回の魔法を見送る。
function onAttackActive(self, clip)
    return true
end

function onAttackHit(self, damage, remainingHp)
    self:hitStop(0.08)
    self:playSound("Attack")
end

function onAttackReceived(self, damage)
    self.lastDamage = damage
end

function onDefeated(self)
    self.lastDamage = nil
end

function onSlash(self) self:playSound("Shake", 0.5) end
function onHealCast(self) self:playSound("Cast", 0.5) end
function onFireCast(self) self:playSound("FireCast", 0.5) end
function onProjectileHit(self) self:playSound("Hit") end

function onFire(self)
    self:spawnProjectile("FireBall", 25, 6)
end

function onHeal(self, amount)
    self:playEffect("Heal")
end
