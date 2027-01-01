local Random = require("ToyKit.Utilities.Random")
local Reaction = require("ToyKit.Utilities.CombatReaction")

---@type StateBehavior
local DodgeAndCounter = {onTick = Reaction.tick}

function DodgeAndCounter:observe(ctx)
    ctx:requestSlot("observe")
end

function DodgeAndCounter:chase(ctx)
    ctx:requestSlot("chase")
end

function DodgeAndCounter:attack(ctx, counter)
    if counter and ctx:hasSlot("counter") then return ctx:requestSlot("counter") end
    return ctx:requestSlot("attack")
end

function DodgeAndCounter:onEnter()
    Reaction.enter(self)
    self.side = 1
end

function DodgeAndCounter:defend(ctx)
    local mode = ctx:param("dodgeDirection")
    local back = mode == 0 or (mode == 3 and Reaction.chance(ctx:param("backwardChance")))
    local side = mode == 2 and self.side or Random.side()
    local direction = back and {x = 0, z = -1, fallbackSide = side}
        or {x = side, z = 0, fallbackSide = -side}
    local result, handle = ctx:requestSlot("dodge", direction)
    if result == "Started" then self.side = -side end
    return result, handle
end

function DodgeAndCounter:canCounter()
    return true
end

function DodgeAndCounter:moveDuration(ctx)
    return ctx:hasSlot("strafe") and ctx:param("strafeSec") or 0
end

function DodgeAndCounter:moveAfterAttack(ctx)
    ctx:requestSlot("strafe", {x = self.side})
end

return DodgeAndCounter
