local M = {}

-- Signal からは値だけが届く。発動時に false を返すと今回の魔法を見送る。
function M.onAttackActive(self, clip)
    return true
end

function M.onAttackHit(self, damage, remainingHp)
    self:hitStop(0.08)
    self:playSound("Attack")
end

function M.onAttackReceived(self, damage)
    self.lastDamage = damage
end

function M.onDefeated(self)
    self.lastDamage = nil
end

function M.onSlash(self) self:playSound("Shake", 0.5) end
function M.onHealCast(self) self:playSound("Cast", 0.5) end
function M.onFireCast(self) self:playSound("FireCast", 0.5) end
function M.onProjectileHit(self) self:playSound("Hit") end

function M.onFire(self)
    self:spawnProjectile("FireBall", 25, 6)
end

function M.onHeal(self, amount)
    self:playEffect("Heal")
end

return M
