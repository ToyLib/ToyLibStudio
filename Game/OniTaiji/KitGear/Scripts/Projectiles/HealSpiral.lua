-- 発動者を中心に周回し、頭上から足元へ降りる。回復量は Momotaro の Action が決める。
local HealSpiral = {}

function HealSpiral:onTick(ctx)
    -- 角速度（度/秒）、上下速度（ワールド単位/秒）
    return "Orbit", -480, -2.5
end

return HealSpiral
