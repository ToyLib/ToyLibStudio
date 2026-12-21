-- 乱数の種は変更しない。抽選は判断する瞬間に一度だけ呼ぶ。
local Random = {}

function Random.range(low, high)
    return low + math.random() * (high - low)
end

function Random.chance(probability)
    return math.random() < probability
end

function Random.side()
    return Random.chance(0.5) and -1 or 1
end

-- XZ 平面で円周上の点を選ぶ。中心からの相対座標を返す。
function Random.circle(radius)
    local angle = Random.range(0, math.pi * 2)
    return radius * math.cos(angle), radius * math.sin(angle)
end

return Random
