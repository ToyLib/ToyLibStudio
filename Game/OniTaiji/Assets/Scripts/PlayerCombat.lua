local M = {}

-- hitStart と hitEnd はアニメーション全体を 1 としたときの割合。
local skills = {
    slash = { hitStart = 0.30, hitEnd = 0.55, range = 3, approach = 2.5, trail = true },
    fire  = { clip = 15, trail = true, hitStart = 0.35, hitEnd = 0.55, mpCost = 10, cooldown = 2 },
    heal  = { clip = 14, trail = false, hitStart = 0.35, hitEnd = 0.55, mpCost = 25, cooldown = 4, heal = 30 },
}

function M.onAttack(self, action, stats)
    local skill = skills[action]
    if stats.hp <= 0 and stats.maxHp > 0 then return false end
    if skill.mpCost and (not stats.magicReady or stats.mp < skill.mpCost) then
        return false
    end
    return skill
end

-- 生存中のみ呼ばれる。
function M.onMpRegen(self, dt, mp, maxMp)
    return math.min(4 * dt, maxMp - mp)
end

return M
