-- 配置ごとに巡回経路の有無を確認する。
---@type StateBehavior
local PatrolOrWatch = {}

-- 巡回や注視を始める前に、いったん待機姿勢を取る。
function PatrolOrWatch:onEnter(ctx)
    ctx:requestSlot("idle")
end

-- 配置ごとの巡回経路と視認状況を調べ、今フレームの行動を選ぶ。
function PatrolOrWatch:onTick(ctx)
    -- 巡回経路があれば巡回を優先する。経路のない配置では待機し、見える相手に向き直る。
    if ctx:trait("hasPatrol") == 1 then
        ctx:requestSlot("patrol")
    elseif ctx:canSee() then
        ctx:requestSlot("faceTarget")
    end
end

return PatrolOrWatch
