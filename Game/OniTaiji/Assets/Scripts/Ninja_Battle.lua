---@type StateBehavior
local Battle = {}

local function chase(self)
    self.mode, self.time, self.attack = "chase", 0, nil
end

local function strafe(self)
    self.mode, self.time = "strafe", 0
    self.side = math.random() < 0.5 and -1 or 1
end

local function afterAttack(self, ctx, distance)
    local status = ctx:status(self.attack)
    if status == "Running" then return end
    if status ~= "Completed" or distance > 2 * ctx:param("attackRange") then
        chase(self)
        return
    end
    local low = ctx:trait("healthRatio") <= ctx:param("lowHpRatio")
    local chance = ctx:param(low and "lowHpRetreatChance" or "retreatChance")
    if math.random() < chance then
        self.mode, self.time = "retreat", 0
    else
        strafe(self)
    end
end

function Battle:onEnter()
    chase(self)
end

function Battle:onTick(ctx, dt)
    local distance = ctx:distance()
    if not distance then return end
    self.time = self.time + dt
    if self.mode == "attack" then
        afterAttack(self, ctx, distance)
    elseif self.mode == "retreat" and self.time >= ctx:param("retreatSec") then
        self.mode, self.time = "observe", 0
    elseif self.mode == "observe" and self.time >= ctx:param("observeSec") then
        if math.random() < ctx:param("strafeAfterObserveChance") then
            strafe(self)
        else
            chase(self)
        end
    elseif self.mode == "strafe" and self.time >= ctx:param("strafeSec") then
        chase(self)
    end

    if self.mode == "chase" then
        ctx:request("ToyKit.Chase")
        if self.time >= ctx:param("attackCooldownSec") and distance <= ctx:trait("meleeReach") then
            local result, handle = ctx:request("ToyKit.Melee")
            if result == "Started" then self.mode, self.attack = "attack", handle end
        end
    elseif self.mode == "retreat" then
        ctx:request("ToyKit.Retreat")
    elseif self.mode == "observe" then
        ctx:request("ToyKit.Observe")
    elseif self.mode == "strafe" then
        ctx:request("ToyKit.Strafe", {x = self.side})
    end
end

return Battle
