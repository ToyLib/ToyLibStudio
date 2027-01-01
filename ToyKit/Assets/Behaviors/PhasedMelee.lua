local ActionWait = require("ToyKit.Utilities.ActionWait")

-- 秒数をマイクロ秒単位にそろえ、単精度の設定値で再試行が1フレーム遅れるのを防ぐ。
local function seconds(value)
    return math.floor(value * 1000000 + 0.5) / 1000000
end

---@type StateBehavior
local PhasedMelee = {}

function PhasedMelee:onEnter()
    -- 再入場時も強化状態と大技の順番を引き継ぐ。
    self.action, self.wait, self.alternate = nil, 0, false
    self.remaining = self.remaining or 0
end

function PhasedMelee:onTick(ctx, dt)
    if self.action then
        if ActionWait.poll(ctx, self.action) then return end
        self.action = nil
        self.wait = ctx:param("attackCooldownSec") * (self.enhanced and ctx:param("phaseCooldownScale") or 1)
        if self.special then self.wait = self.wait + seconds(ctx:param("specialExtraCooldownSec")) end
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:requestSlot("observe")
        return
    end

    local change = not self.enhanced and (ctx:trait("healthRatio") or 1) <= ctx:param("lowHpRatio")
    local playChange = change and ctx:hasSlot("phaseChange")
    if change and not playChange then self.enhanced = true end
    local far = distance > ctx:param("attackRange")
    local ready = self.enhanced and self.remaining == 0
    local leap = ready and far and distance <= ctx:param("leapRange") and ctx:hasSlot("leapAttack")
    local close = ready and not far and ctx:hasSlot("specialAttack")
    local result, handle
    if playChange then
        result, handle = ctx:requestSlot("phaseChange")
    elseif leap then
        result, handle = ctx:requestSlot("leapAttack")
    elseif far then
        ctx:requestSlot("chase")
        return
    elseif close then
        result, handle = ctx:requestSlot("specialAttack")
    elseif self.alternate and ctx:hasSlot("alternateAttack") then
        result, handle = ctx:requestSlot("alternateAttack")
    else
        result, handle = ctx:requestSlot("attack")
    end
    if result ~= "Started" then
        self.wait = seconds(ctx:param("retrySec"))
        return
    end
    self.action, self.special = handle, leap or close
    if playChange then
        self.enhanced = true
    elseif self.special then
        self.remaining = ctx:param("specialInterval")
    else
        self.alternate = not self.alternate
        self.remaining = math.max(0, self.remaining - 1)
    end
end

return PhasedMelee
