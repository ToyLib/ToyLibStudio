local ActionWait = require("ToyKit.Utilities.ActionWait")

-- HP が境界以下のときは短い間隔で攻撃する。HP 未設定の場合は通常の間隔を使う。
---@type StateBehavior
local Berserker = {}

function Berserker:onEnter(ctx)
    self.attack = nil
    self.waited = ctx:param("attackCooldownSec")
end

function Berserker:onTick(ctx, dt)
    -- 同じ攻撃の実行中は、新しい移動や攻撃を要求しない。
    if self.attack then
        local waiting = ActionWait.poll(ctx, self.attack)
        if waiting then
            return
        end
        self.attack = nil
        self.waited = 0
    end

    local distance = ctx:distance()
    if not distance then
        self:onEnter(ctx)
        ctx:request("ToyKit.Idle")
        return
    end

    self.waited = self.waited + dt
    if distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
        return
    end
    local interval = ctx:param("attackCooldownSec")
    local ratio = ctx:trait("healthRatio")
    if ratio and ratio <= ctx:param("lowHpRatio") then
        interval = interval * ctx:param("rageFactor")
    end
    if self.waited < interval then
        ctx:request("ToyKit.Observe")
        return
    end

    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.attack = handle
    end
end

return Berserker
