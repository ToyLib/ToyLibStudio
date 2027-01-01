local ActionWait = require("ToyKit.Utilities.ActionWait")

---@type StateBehavior
local MultiMelee = {}

function MultiMelee:onEnter()
    self.action, self.wait, self.finishing = nil, 0, nil
end

function MultiMelee:onTick(ctx, dt)
    if self.action then
        if ActionWait.poll(ctx, self.action) then return end
        self.action = nil
        self.wait = ctx:param("attackCooldownSec") + (self.finishing and ctx:param("finisherExtraCooldownSec") or 0)
    end
    local distance = ctx:distance()
    if not distance then return end
    self.wait = math.max(0, self.wait - dt)
    if self.wait > 0 then
        ctx:requestSlot("observe")
        return
    end
    if distance > ctx:param("attackRange") then
        ctx:requestSlot("chase")
        return
    end

    -- 初回は nil。通常技の開始後だけ追撃できる。
    local chance = ctx:param("finisherChance")
    local finish = self.finishing == false and ctx:hasSlot("finisher")
        and (chance >= 1 or (chance > 0 and math.random() < chance))
    local result, handle
    if finish then
        result, handle = ctx:requestSlot("finisher")
    elseif distance <= ctx:param("closeRange") and ctx:hasSlot("closeAttack") then
        result, handle = ctx:requestSlot("closeAttack")
    else
        result, handle = ctx:requestSlot("attack")
    end
    if result == "Started" then
        self.finishing, self.action = finish, handle
    else
        self.wait = ctx:param("retrySec")
    end
end

return MultiMelee
