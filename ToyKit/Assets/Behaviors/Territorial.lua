---@type StateBehavior
local Territorial = {}

function Territorial:onEnter()
    self.returning = false
end

-- 出現位置からの距離で追跡を制限する。帰還中は対象につられて引き返さない。
function Territorial:onTick(ctx)
    local home = ctx:offsetDistance()
    local distance = ctx:distance()
    local radius = ctx:param("guardRadius")
    local stop = ctx:param("stopDistance")
    local inside = distance and ctx:targetHomeDistance() <= radius
    if home < 0.05 then
        self.returning = false
    elseif not inside or home > radius then
        self.returning = true
    end

    if self.returning then
        ctx:request("ToyKit.WalkToOffset", {x = 0, z = 0, speed = ctx:param("returnSpeed")})
    elseif not inside then
        ctx:request("ToyKit.Idle")
    elseif distance > stop + 0.001 then
        ctx:request("ToyKit.AdjustDistance", {stopDistance = stop, speed = ctx:param("chaseSpeed")})
    else
        ctx:request("ToyKit.Idle")
        ctx:request("ToyKit.FaceTarget")
    end
end

return Territorial
