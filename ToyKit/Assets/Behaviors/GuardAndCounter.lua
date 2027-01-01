local Reaction = require("ToyKit.Utilities.CombatReaction")

---@type StateBehavior
local GuardAndCounter = {onEnter = Reaction.enter, onTick = Reaction.tick}

function GuardAndCounter:observe(ctx)
    ctx:requestSlot("observe")
end

function GuardAndCounter:chase(ctx)
    ctx:requestSlot("chase")
end

function GuardAndCounter:attack(ctx, counter)
    if counter and ctx:hasSlot("counter") then return ctx:requestSlot("counter") end
    return ctx:requestSlot("attack")
end

function GuardAndCounter:defend(ctx)
    return ctx:requestSlot("guard", {duration = ctx:param("guardDurationSec")})
end

function GuardAndCounter:canCounter(ctx, handle)
    return ctx:guardSucceeded(handle)
end

function GuardAndCounter:moveDuration(ctx)
    return ctx:hasSlot("retreat") and ctx:param("retreatSec") or 0
end

function GuardAndCounter:moveAfterAttack(ctx)
    ctx:requestSlot("retreat")
end

return GuardAndCounter
