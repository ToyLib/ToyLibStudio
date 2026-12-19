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
