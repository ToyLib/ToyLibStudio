local Flight = require("ToyKit.Utilities.Flight")
local Wait = require("ToyKit.Utilities.ActionWait")

---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action, self.side, self.wait = nil, 1, 0
    self.last, self.slash, self.retreat = nil, false, 0
    self.aiming, self.retry, self.shift, self.adjust = false, false, 0, 0
end

local function finish(self, ctx)
    ctx:request("ToyKit.EndAim")
    self.aiming = false
end

-- 射線が遮られた場合だけ一度横へ移動し、同じ攻撃を再試行する。
local function fire(self, ctx, dt)
    if self.shift > 0 then
        self.shift = self.shift - dt
        ctx:request("ToyKit.SeekShotPath", {x = self.side})
        return
    end
    ctx:request("ToyKit.Aim")
    local result, handle = ctx:request("ToyKit.ProjectileAttack")
    if result == "Started" then
        self.action = handle
    elseif not self.retry and ctx:request("ToyKit.SeekShotPath", {x = self.side}) == "Started" then
        self.retry, self.shift = true, ctx:param("strafeSec") - dt
    else
        ctx:request("ToyKit.EndAim")
        -- 強制着地時は離陸地点を変えるため、着地まで aiming を維持する。
        if ctx:trait("airborneAttack") == 0 then self.aiming = false end
    end
end

local function melee(self, ctx)
    local result, handle = ctx:request("ToyKit.Melee")
    if result == "Started" then
        self.action = handle
        return true
    end
    return false
end

function Battle:onTick(ctx, dt)
    local keep = ctx:param("keepRange") == 1
    local air = ctx:trait("airborneAttack") == 1
    local phase = air and ctx:trait("flight") or Flight.Grounded
    local d = ctx:distance()
    local near, far = ctx:param("shotNear"), ctx:param("shotFar")
    if self.action then
        if Wait.poll(ctx, self.action) then return end
        self.action = nil
        if self.aiming then
            finish(self, ctx)
            return
        elseif keep then
            self.side = -self.side
        else
            self.wait, self.retreat = ctx:param("attackCooldownSec"), ctx:param("retreatSec")
        end
    end
    if phase == Flight.AtAltitude then
        -- 追従から高度を引き継いだ直後も、攻撃に使う時間だけを計る。
        if not self.aiming then
            self.aiming, self.adjust = true, ctx:param("adjustSec")
        end
        if not d or (not keep and d <= ctx:param("attackRange")) then
            ctx:request("ToyKit.EndAim")
        elseif keep and (d < near or d > far) then
            if self.adjust <= 0 then
                ctx:request("ToyKit.EndAim")
                return
            end
            self.adjust = self.adjust - dt
            local speed = ctx:param(d < near and "retreatSpeed" or "moveSpeed")
            ctx:request("ToyKit.AdjustDistance", {stopDistance = (near + far) / 2, speed = speed})
        elseif not keep or ctx:request("ToyKit.WaitForShot") ~= "Started" then
            fire(self, ctx, dt)
        end
        return
    end
    if phase ~= Flight.Grounded then return end
    if not air and self.aiming then
        if d then fire(self, ctx, dt) else finish(self, ctx) end
        return
    end
    if self.aiming and keep then self.wait = 0.5 end
    self.aiming = false
    if not d then return end
    self.wait = math.max(0, self.wait - dt)
    if keep then
        if d >= near then self.last, self.slash = nil, false end
        if d < near then
            if not self.slash and d <= ctx:param("attackRange") and melee(self, ctx) then
                self.slash = true
            elseif self.last and d <= self.last + 0.001 then
                ctx:request("ToyKit.Strafe", {x = self.side})
                self.last = nil
            else
                ctx:request("ToyKit.Retreat")
                self.last = d
            end
            return
        end
    else
        if ctx:request("ToyKit.WaitForShot") == "Started" then return end
        if self.retreat > 0 and d < near and (not self.last or d > self.last + 0.001) then
            self.retreat, self.last = self.retreat - dt, d
            ctx:request("ToyKit.Retreat")
            return
        end
        self.retreat, self.last = 0, nil
        if self.wait > 0 then
            ctx:request("ToyKit.Observe")
            return
        end
    end
    if d >= near and d <= far then
        if self.wait > 0 then
            ctx:request("ToyKit.Strafe", {x = self.side})
        elseif ctx:request("ToyKit.BeginAim") == "Started" then
            self.aiming, self.retry, self.shift, self.adjust = true, false, 0, 0
            self.side = -self.side
            if not air then fire(self, ctx, dt) end
        elseif keep then
            ctx:request("ToyKit.Observe")
        else
            ctx:request("ToyKit.Chase")
        end
    elseif d <= ctx:param("attackRange") and d <= ctx:trait("meleeReach") then
        melee(self, ctx)
    else
        ctx:request("ToyKit.Chase")
    end
end

return Battle
