-- 戦闘中の入力。消費・詠唱・発動の判定は個体ごとの PlayerCombat に任せる。
local input = require("PlayerInput")

function onEnter(self)
    self.visits = (self.visits or 0) + 1
end

function onInput(self)
    return input.onInput(self)
end
