local ActionWait = require("ToyKit.Utilities.ActionWait")
local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local StrafeAndAttack = {}

function StrafeAndAttack:onEnter(ctx)
    self.alternate = ctx:param("alternateSide") ~= 0
    self.attack, self.wait = nil, 0
    self.side = self.alternate and 1 or nil
    self.left = ctx:param("strafeSec")
end

function StrafeAndAttack:onTick(ctx, dt)
    if self.attack then
        if ActionWait.poll(ctx, self.attack) then return end
        self.attack = nil
        self.side = self.alternate and -self.side or nil
        self.left = ctx:param("strafeSec")
        self.wait = ctx:param("attackCooldownSec")
    end
    local distance = ctx:distance()
    if not distance then
        if not self.alternate then
            self:onEnter(ctx)
            ctx:requestSlot("idle")
        end
        return
    end
    self.wait = math.max(0, self.wait - dt)
    local range = ctx:param("attackRange")
    if range == 0 then range = ctx:trait("meleeReach") end
    local start = ctx:param("strafeRange")
    if distance > (start > 0 and start or range) then
        if not self.alternate then self.side = nil end
        ctx:requestSlot("chase")
        return
    end
    if not self.side then
        self.side = Random.side()
        self.left = ctx:param("strafeSec")
    end
    -- 攻撃後の待機と並行して回り込む。
    if self.left > 0 and (self.alternate or distance >= 0.1) then
        self.left = self.left - dt
        local result = ctx:requestSlot("strafe", {x = self.side})
        if result ~= "Started" and ctx:param("reverseOnBlocked") ~= 0 then self.side = -self.side end
        return
    elseif self.wait > 0 then
        ctx:requestSlot("observe")
        return
    elseif distance > range then
        ctx:requestSlot("chase")
        return
    end
    local result, handle
    self.usedClose = ctx:hasSlot("closeAttack") and distance <= ctx:param("closeRange")
        and (not self.usedClose or ctx:param("avoidRepeat") == 0)
    if self.usedClose then
        result, handle = ctx:requestSlot("closeAttack")
    else
        result, handle = ctx:requestSlot("attack")
    end
    if result == "Started" then self.attack = handle end
end

return StrafeAndAttack
