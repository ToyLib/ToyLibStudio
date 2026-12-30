-- お爺さんは巡回経路のある場所では歩き、経路がない場所ではその場で相手を見守る。
---@type StateBehavior
local Watch = {}

-- 巡回や注視を始める前に、いったん待機姿勢を取る。
function Watch:onEnter(ctx)
    ctx:request("ToyKit.Idle")
end

-- 配置ごとの巡回経路と視認状況を調べ、今フレームの行動を選ぶ。
function Watch:onTick(ctx)
    -- 巡回経路があれば巡回を優先する。経路のない配置では待機し、見える相手に向き直る。
    if ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    elseif ctx:canSee() then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Watch
