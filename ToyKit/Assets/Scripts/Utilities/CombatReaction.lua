-- 防御・回避で共有する反応予約と反撃判断。攻撃ごとに一度だけ抽選する。
local Wait = require("ToyKit.Utilities.ActionWait")
local Reaction = {}

local function chance(p)
    return p >= 1 or (p > 0 and math.random() < p)
end

Reaction.chance = chance

function Reaction.enter(self)
    self.target, self.seen, self.action = 0, {}, nil
    self.defenseTarget, self.pending, self.counter = nil, false, false
    self.delay, self.cooldown, self.move, self.idle = 0, 0, 0, 0
end

function Reaction.tick(self, ctx, dt)
    local target, attack, distance = ctx:targetId(), ctx:targetAttackId(), ctx:distance()
    if target ~= self.target then
        self.target = target
        self.counter, self.pending = false, false
        if self.defenseTarget then self.defenseTarget = 0 end
        self.idle, self.move = 0, 0
    end
    if self.action then
        local waiting, status = Wait.poll(ctx, self.action)
        if waiting then return end
        if self.defenseTarget then
            self.counter = self.defenseTarget == target and distance and distance <= ctx:param("attackRange") and status == "Completed"
                and self:canCounter(ctx, self.action) and chance(ctx:param("counterChance"))
            self.delay = ctx:param("counterDelaySec")
        else
            self.cooldown = ctx:param("attackCooldownSec")
            self.move = self:moveDuration(ctx)
        end
        self.action, self.defenseTarget, self.idle = nil, nil, 0
    end
    if not distance then return end

    self.cooldown = math.max(0, self.cooldown - dt)
    local near = distance <= ctx:param("attackRange")
    if self.counter and not near then self.counter = false end
    local threat = attack ~= 0 and distance <= ctx:param("reactionRange") and ctx:targetFacingMe()
    if attack ~= 0 and attack ~= self.seen[target] then
        self.seen[target] = attack
        self.pending = not self.counter and threat and chance(ctx:param("reactionChance"))
        if self.pending then
            self.delay, self.idle, self.move = ctx:param("reactionDelaySec"), 0, 0
        end
    end
    self.pending = self.pending and threat
    if self.pending or self.counter then
        self.delay = self.delay - dt
        if self.delay > 0 then
            self:observe(ctx)
            return
        end
        if self.pending then
            self.pending = false
            local result, handle = self:defend(ctx)
            if result == "Started" then
                self.action, self.defenseTarget = handle, target
            else
                self:observe(ctx)
            end
            return
        end
    elseif self.move > 0 then
        self.move = self.move - dt
        self:moveAfterAttack(ctx)
        return
    elseif not near then
        self.idle = 0
        self:chase(ctx)
        return
    else
        self.idle = self.idle + dt
        if self.cooldown > 0 or self.idle < ctx:param("proactiveAttackSec") then
            self:observe(ctx)
            return
        end
    end
    local result, handle = self:attack(ctx, self.counter)
    self.counter, self.idle = false, 0
    if result == "Started" then self.action = handle end
end

return Reaction
