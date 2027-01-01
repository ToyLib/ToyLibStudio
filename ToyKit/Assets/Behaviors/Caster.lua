local ActionWait = require("ToyKit.Utilities.ActionWait")
local Random = require("ToyKit.Utilities.Random")

---@type StateBehavior
local Caster = {}

function Caster:onEnter(ctx)
    self.arts = {function(ctx) return ctx:requestSlot("cast1") end}
    if ctx:hasSlot("cast2") then
        table.insert(self.arts, function(ctx) return ctx:requestSlot("cast2") end)
    end
    if ctx:hasSlot("cast3") then
        table.insert(self.arts, function(ctx) return ctx:requestSlot("cast3") end)
    end
    if ctx:hasSlot("cast4") then
        table.insert(self.arts, function(ctx) return ctx:requestSlot("cast4") end)
    end
    local pattern = ctx:hasSlot("melee") and ctx:param("castPattern") or 0
    self.alternate, self.afterCycle = pattern == 1, pattern == 2
    self.melee = self.alternate
    self.action, self.nextArt, self.side = nil, 1, 0
    self.elapsed, self.delay = 0, ctx:param("initialWaitSec")
end

function Caster:onTick(ctx, dt)
    local distance = ctx:distance()
    if self.alternate and not distance then return end
    if self.action then
        if ActionWait.poll(ctx, self.action) then return end
        self.action, self.elapsed, self.side = nil, 0, 0
        self.delay = ctx:param("attackCooldownSec")
        if self.alternate then
            self.melee = not self.melee
        elseif self.melee then
            self.delay = self.delay + ctx:param("cycleExtraCooldownSec")
        end
        local chance = ctx:param("strafeAfterObserveChance")
        if ctx:hasSlot("strafe") and chance > 0 and math.random() < chance then
            self.side = Random.side()
        end
    end
    if not distance then return end
    self.elapsed = self.elapsed + dt
    if self.elapsed < self.delay then
        ctx:requestSlot("observe")
        return
    end
    if self.side ~= 0 and self.elapsed < self.delay + ctx:param("strafeSec") then
        ctx:requestSlot("strafe", {x = self.side})
        return
    end

    local timeout = ctx:param("forceCastSec")
    if self.alternate and timeout > 0 and self.elapsed > timeout then self.melee = false end
    local range = ctx:param("castRange")
    -- 詠唱圏外では一巡後の近接攻撃をまだ取り消さない。
    if not self.alternate and distance > range then
        ctx:requestSlot("chase")
        return
    end
    if self.melee and distance > (self.alternate and ctx:trait("meleeReach") or ctx:param("attackRange")) then
        if self.alternate then
            ctx:requestSlot("chase")
            return
        end
        self.melee = false
    end
    if self.melee or distance <= range then
        local result, handle
        if self.melee then
            result, handle = ctx:requestSlot("melee")
        else
            result, handle = self.arts[self.nextArt](ctx)
        end
        if result == "Started" then
            self.action = handle
            if not self.melee then self.nextArt = self.nextArt % #self.arts + 1 end
            if not self.alternate then
                self.melee = self.afterCycle and not self.melee and self.nextArt == 1
            end
            return
        end
    end
    ctx:requestSlot("chase")
end

return Caster
