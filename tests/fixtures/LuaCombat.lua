function onPlayerStart(self)
    return { maxMp = 60, animationSpeed = 2 }
end

function onAttack(self, action, stats)
    if action == "heal" then
        if stats.hp == stats.maxHp then return false end
        return { clip = 9, trail = true, mpCost = 7, cooldown = 1, heal = stats.maxHp - stats.hp }
    elseif action == "slash" then
        return { hitStart = 0.1, hitEnd = 0.2, range = 5, approach = 1 }
    end
    -- 不正な設定を途中まで適用しない。
    return { mpCost = 1, cooldown = -1 }
end

function onMpRegen(self, dt, mp, maxMp)
    return (maxMp - mp) * dt
end

function onAttackReceived(self, damage)
    self.interrupted = damage > 5
end

function onAttackActive(self, clip)
    return not (self.interrupted and clip == 15)
end

-- 旧 self: 形式も同じ要求を返す。同じ種類の要求は最後の一件を使う。
function onFire(self)
    self:spawnProjectile("FireBall", 40, 9)
    self:spawnProjectile("FireBall", 30, 7)
end

function onHeal(self, amount)
    self:playEffect("Heal")
    return false
end

function onBrokenEffect(self)
    self:playEffect("Heal")
    error("cancel pending effects")
end

function onInvalidClip(self)
    return { clip = -1 }
end
