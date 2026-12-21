local ActionWait = require("ToyKit.Utilities.ActionWait")
local Cooldown = require("ToyKit.Utilities.Cooldown")

---@type StateBehavior
local M = {}

function M:onEnter(ctx)
    self.attack = nil
    self.cooldown = Cooldown.new()
end

function M:onTick(ctx, dt)
    if self.attack then
        if ActionWait.poll(ctx, self.attack) then return end
        -- 攻撃の終了から次の攻撃までの時間を計ります。
        self.attack = nil
        Cooldown.start(self.cooldown, ctx:param("cooldownSec"))
    else
        Cooldown.update(self.cooldown, dt)
    end

    local distance = ctx:distance()
    if not distance then
        ctx:request("ToyKit.Idle")
    elseif distance > ctx:trait("meleeReach") then
        ctx:request("ToyKit.Chase")
    elseif not Cooldown.ready(self.cooldown) then
        -- 待ち時間の行動を変更すると、戦い方に個性を出せます。
        ctx:request("ToyKit.Observe")
    else
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then self.attack = handle end
    end
end

return M
