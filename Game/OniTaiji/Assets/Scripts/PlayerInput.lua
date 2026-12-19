local M = {}

-- モーション名はキャラクターに設定されたクリップに対応する。
local function move(self)
    if self:pressed("A") then
        self:jump()
        self:playMotion("jump")
    elseif self:isAirborne() then
        self:playMotion("jump")
    elseif not self:isMoving() then
        self:playMotion("idle")
    elseif self:isTargetLocked() then
        self:playMotion("lockOnMove")
    else
        self:playMotion("run")
    end
end

local function attack(self)
    if self:pressed("X") then return "heal" end
    if self:pressed("B") then return "slash" end
    if self:pressed("Y") then return "fire" end
end

function M.onInput(self)
    if not self:isHitStopping() then
        if self:isMovable() then move(self) end
        if self:pressed("L1") then self:selectPrevTarget() end
        if self:pressed("R1") then self:selectNextTarget() end
        if self:down("L2") and self:isMovable() then
            return attack(self)
        end
    end

    -- ヒットストップ中もロック解除は受け付ける。
    if not self:down("L2") and self:pressed("B") then
        self:releaseTarget()
    end
end

return M
