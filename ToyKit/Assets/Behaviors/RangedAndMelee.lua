local Flight = require("ToyKit.Utilities.Flight")
local Wait = require("ToyKit.Utilities.ActionWait")

---@type StateBehavior
local Battle = {}

function Battle:onEnter()
    self.action, self.side, self.wait = nil, 1, 0
    self.dodging, self.triedDodge, self.reposition, self.postSide = false, false, 0, 1
    self.last, self.slash, self.retreat = nil, false, 0
    self.aiming, self.retry, self.shift, self.adjust = false, false, 0, 0
end

local function finish(self, ctx)
    ctx:requestSlot("endAim")
    self.aiming = false
end

-- 射線が遮られた場合だけ一度横へ移動し、同じ攻撃を再試行する。
local function fire(self, ctx, dt)
    if self.shift > 0 then
        self.shift = self.shift - dt
        ctx:requestSlot("seekShotPath", {x = self.side})
        return
    end
    ctx:requestSlot("aim")
    local result, handle = ctx:requestSlot("projectileAttack")
    if result == "Started" then
        self.action = handle
    elseif not self.retry and ctx:requestSlot("seekShotPath", {x = self.side}) == "Started" then
        self.retry, self.shift = true, ctx:param("strafeSec") - dt
    else
        ctx:requestSlot("endAim")
        -- 強制着地時は離陸地点を変えるため、着地まで aiming を維持する。
        if ctx:trait("airborneAttack") == 0 then self.aiming = false end
    end
end

local function melee(self, ctx)
    local result, handle = ctx:requestSlot("attack")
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
    local response = ctx:param("closeResponse")
    local meleeAllowed = response ~= 4 and ctx:hasSlot("attack")
    local custom = response ~= 0 or not meleeAllowed
    if self.action then
        local waiting, status = Wait.poll(ctx, self.action)
        if waiting then return end
        self.action = nil
        if self.dodging then
            self.dodging = false
        elseif self.aiming then
            local chance = ctx:param("repositionChance")
            if status == "Completed" and chance > 0 and (chance >= 1 or math.random() < chance) then
                self.reposition = ctx:param("repositionSec")
                local mode = ctx:param("repositionMode")
                if mode == 0 then self.postSide = -self.postSide
                elseif mode == 1 then self.postSide = math.random() < .5 and -1 or 1
                else self.postSide = 0 end
            end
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
        local tooClose = d and ((not custom and d <= ctx:param("attackRange")) or (custom and d < near))
        if not d or (not keep and tooClose) then
            ctx:requestSlot("endAim")
        elseif keep and (d < near or d > far) then
            if self.adjust <= 0 then
                ctx:requestSlot("endAim")
                return
            end
            self.adjust = self.adjust - dt
            local speed = ctx:param(d < near and "retreatSpeed" or "moveSpeed")
            ctx:requestSlot("adjustDistance", {stopDistance = (near + far) / 2, speed = speed})
        elseif not keep or ctx:requestSlot("waitForShot") ~= "Started" then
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
    if not d then
        self.reposition, self.triedDodge = 0, false
        return
    end
    self.wait = math.max(0, self.wait - dt)
    if d >= near then self.triedDodge = false end
    if self.reposition > 0 and d >= near and d <= far then
        self.reposition = self.reposition - dt
        if self.postSide == 0 then ctx:requestSlot("retreat")
        else ctx:requestSlot("strafe", {x = self.postSide}) end
        return
    end
    self.reposition = 0
    if keep or custom then
        if d >= near then self.last, self.slash = nil, false end
        if d < near then
            -- 距離が戻るまで抽選は一度。回避を開始できなければ後退する。
            if response == 3 and not self.triedDodge and d <= ctx:param("dodgeRange") and ctx:hasSlot("dodge") then
                self.triedDodge = true
                local chance = ctx:param("dodgeChance")
                if chance >= 1 or (chance > 0 and math.random() < chance) then
                    local result, handle = ctx:requestSlot("dodge", {x = 0, z = -1, fallbackSide = self.side})
                    if result == "Started" then
                        self.action, self.dodging, self.last = handle, true, nil
                        return
                    end
                end
            end
            local stuck = self.last and d <= self.last + 0.001
            if meleeAllowed and (response <= 1 or stuck) and not self.slash
                and d <= ctx:param("attackRange") and melee(self, ctx) then
                self.slash = true
            elseif stuck then
                ctx:requestSlot("strafe", {x = self.side})
                self.last = nil
            else
                ctx:requestSlot("retreat")
                self.last = d
            end
            return
        end
    end
    if not keep then
        if ctx:requestSlot("waitForShot") == "Started" then return end
        if self.retreat > 0 and d < near and (not self.last or d > self.last + 0.001) then
            self.retreat, self.last = self.retreat - dt, d
            ctx:requestSlot("retreat")
            return
        end
        self.retreat, self.last = 0, nil
        if self.wait > 0 then
            ctx:requestSlot("observe")
            return
        end
    end
    if d >= near and d <= far then
        if self.wait > 0 then
            ctx:requestSlot("strafe", {x = self.side})
        elseif ctx:requestSlot("beginAim") == "Started" then
            self.aiming, self.retry, self.shift, self.adjust = true, false, 0, 0
            self.side = -self.side
            if not air then fire(self, ctx, dt) end
        elseif keep then
            ctx:requestSlot("observe")
        else
            ctx:requestSlot("chase")
        end
    elseif meleeAllowed and d <= ctx:param("attackRange") and d <= ctx:trait("meleeReach") then
        melee(self, ctx)
    else
        ctx:requestSlot("chase")
    end
end

return Battle
